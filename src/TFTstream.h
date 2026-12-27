// TFTstream.h - TFTstream 0.1.0
// TFT ディスプレイへのテキスト・数値出力をストリーム風 (<<) に
// 扱うコア。C++11 ヘッダオンリー。コアは Arduino / 特定描画
// ドライバ非依存。既存ドライバ (TFT_eSPI / LovyanGFX /
// Adafruit_GFX 等) は薄いアダプタで「ドライバ概念」に適合させる
// (例: TFTstreamAdafruitGfx.h、opt-in)。
// 6原則: Low RAM / Low CPU / High Speed / High Quality /
//        Low Storage / Very Useful
//
// 位置付け: ドメイン層。フルフレーム
// バッファは持たない。差分描画 (変わっていないフィールドは
// 再描画しない) の意味論をコアに置き、SPI 転送量を削る。
// フォント・文字幅・実描画はドライバ側の責務で、コアは
// text_width() / line_height() の照会結果だけを使う。
//
// 使い方:
//   #include "TFTstream.h"
//   #include "TFTstreamAdafruitGfx.h"  // 使うドライバのアダプタ
//
//   tftstream::AdafruitGfxDriver<Adafruit_ILI9341> drv(tft);
//   tftstream::Display<
//       tftstream::AdafruitGfxDriver<Adafruit_ILI9341>, 4, 16>
//       screen(drv);   // フィールド4個、各16文字までキャッシュ
//   screen.begin(tftstream::color::Black);
//   screen.cursor(0, 0) << tftstream::fg(tftstream::color::White)
//                       << "Temp " << 23 << "C";
//   // 差分フィールド: 同じ値なら再描画しない
//   screen.field(0, 0, 16) << "T=" << tftstream::fixed(235, 1);
//
// ドライバ概念 (テンプレート静的インターフェース、仮想関数なし):
//   bool    begin();                       // 初期化成否
//   int16_t width() const;                 // 画面幅 px
//   int16_t height() const;                // 画面高さ px
//   void fill_rect(int16_t x, int16_t y, int16_t w, int16_t h,
//                  uint16_t color565);
//   void draw_text(int16_t x, int16_t y, const char *text,
//                  uint16_t fg565, uint16_t bg565);
//   int16_t text_width(const char *text);  // 現在フォントでの幅 px
//   int16_t line_height();                 // 1行の高さ px (消去用)
//
// 設計の要点:
// - 数値フォーマットは固定長バッファ内で自前完結する。
//   snprintf を使わない (AVR では float printf が既定で無効、
//   リンクサイズも大きい)。整数は自前変換、固定小数は
//   fixed(235, 1) = "23.5" のように float なしで書ける。
//   float 表示は fval() の opt-in で、呼ばなければ float
//   フォーマットコードは乗らない。
// - 桁あふれ・バッファ不足は黙って切らず fail (Overflow) で
//   示し、その断片は描画しない。状態語彙は他 Stream と統一:
//   good / fail、sticky、clear() は状態のみリセット
//   (フィールドキャッシュは変えない)。
// - 差分フィールドは opt-in。Display<Driver> (FieldCount=0)
//   ではキャッシュ RAM は 0。field() の戻り値は一時オブジェクト
//   として使い、式の終わり (デストラクタ) で確定する:
//     screen.field(0, 0, 16) << "T=" << 23;
//   前回と同じ文字列・位置・色ならドライバを一切呼ばない。
//   変わったら旧表示範囲を背景色の矩形で消してから描く
//   (残像消去。可変幅フォントでも矩形塗り前提で消える。
//   ただし背景が単色でない画面では矩形が目立つ。README 参照)。
// - cursor() の << は断片ごとに即描画し、text_width 分だけ
//   x を進める。画面外から始まる描画は fail (OutOfRange)。
//   画面右端をはみ出す断片はドライバ側クリップに任せて描く。
// - 初期化失敗は begin() が false (Error::Driver) を返し、
//   ストリーム状態は汚れない (再試行可能)。未初期化での描画は
//   fail (NotInitialized)。
#ifndef TFTSTREAM_H
#define TFTSTREAM_H

// AVR の avr-gcc には C++ 標準ヘッダが無いため C ヘッダを使う
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define TFTSTREAM_VERSION "0.1.0"

namespace tftstream {

// 状態ビット (他 Stream と共通の語彙。出力専用なので eof は無い)
enum StateBits {
    goodbit = 0,
    failbit = 1 << 1
};

enum class Error : uint8_t {
    None,
    NotInitialized,  // begin() 前 / 初期化失敗後に描画した
    Driver,          // ドライバ初期化失敗 (begin が false)
    Overflow,        // フォーマット/フィールド容量あふれ
    OutOfRange       // 画面外・フィールド番号範囲外
};

// RGB565 色。ドライバが別形式ならアダプタ側で変換する。
namespace color {
static const uint16_t Black   = 0x0000;
static const uint16_t White   = 0xFFFF;
static const uint16_t Red     = 0xF800;
static const uint16_t Green   = 0x07E0;
static const uint16_t Blue    = 0x001F;
static const uint16_t Yellow  = 0xFFE0;
static const uint16_t Cyan    = 0x07FF;
static const uint16_t Magenta = 0xF81F;
static const uint16_t Gray    = 0x8410;
}  // namespace color

// マニピュレータ (型で表現する。cursor / field 両方に効く)
struct FgManip { uint16_t color; };
struct BgManip { uint16_t color; };
struct WidthManip { uint8_t width; };  // 最小桁数 (右寄せ空白詰め)
struct HexManip { bool on; };
inline FgManip fg(uint16_t c) { FgManip m; m.color = c; return m; }
inline BgManip bg(uint16_t c) { BgManip m; m.color = c; return m; }
inline WidthManip width(uint8_t w) { WidthManip m; m.width = w; return m; }
inline HexManip hex() { HexManip m; m.on = true; return m; }
inline HexManip dec() { HexManip m; m.on = false; return m; }

// 固定小数 (float なし): fixed(235, 1) -> "23.5",
// fixed(-5, 2) -> "-0.05"。scaled は 10^decimals 倍した整数。
struct Fixed {
    int32_t scaled;
    uint8_t decimals;
};
inline Fixed fixed(int32_t scaled, uint8_t decimals) {
    Fixed f; f.scaled = scaled; f.decimals = decimals; return f;
}

// float 表示 (opt-in。使わなければコードは乗らない)。
// 四捨五入 (絶対値) で decimals 桁に丸める。
struct FloatVal {
    float value;
    uint8_t decimals;
};
inline FloatVal fval(float v, uint8_t decimals) {
    FloatVal f; f.value = v; f.decimals = decimals; return f;
}

namespace detail {

// 固定長フォーマットバッファ。あふれたら ok=false で保持し、
// 呼び出し側が fail にする (黙って切らない)。
template <size_t Cap>
struct FmtBuf {
    char buf[Cap + 1];
    uint8_t len;
    bool ok;
    FmtBuf() : len(0), ok(true) { buf[0] = '\0'; }
    void reset() { len = 0; ok = true; buf[0] = '\0'; }
    void push_char(char c) {
        if (len >= Cap) { ok = false; return; }
        buf[len++] = c;
        buf[len] = '\0';
    }
    void push_str(const char *s) {
        if (s == NULL) { ok = false; return; }
        while (*s != '\0') push_char(*s++);
    }
    // 符号なし整数 (10進 or 16進)。桁は逆順に溜めて反転する。
    void push_uint(uint32_t v, bool hex_mode) {
        char tmp[10];  // 32bit 10進で最大10桁
        uint8_t n = 0;
        if (v == 0) tmp[n++] = '0';
        while (v != 0) {
            const uint32_t d = hex_mode ? (v & 0xFu) : (v % 10u);
            tmp[n++] = static_cast<char>(d < 10 ? '0' + d
                                                : 'A' + (d - 10));
            v = hex_mode ? (v >> 4) : (v / 10u);
        }
        while (n > 0) push_char(tmp[--n]);
    }
    void push_int(int32_t v, bool hex_mode) {
        if (hex_mode) {  // 16進はビットパターンとして出す
            push_uint(static_cast<uint32_t>(v), true);
            return;
        }
        if (v < 0) {
            push_char('-');
            // INT32_MIN でも溢れないよう符号なしで絶対値を取る
            push_uint(static_cast<uint32_t>(-(v + 1)) + 1u, false);
        } else {
            push_uint(static_cast<uint32_t>(v), false);
        }
    }
    void push_fixed(int32_t scaled, uint8_t decimals) {
        if (decimals > 9) { ok = false; return; }
        uint32_t scale = 1;
        for (uint8_t i = 0; i < decimals; ++i) scale *= 10u;
        uint32_t mag;
        if (scaled < 0) {
            push_char('-');
            mag = static_cast<uint32_t>(-(scaled + 1)) + 1u;
        } else {
            mag = static_cast<uint32_t>(scaled);
        }
        push_uint(mag / scale, false);
        if (decimals > 0) {
            push_char('.');
            uint32_t frac = mag % scale;
            // 小数部はゼロ詰めで decimals 桁
            char tmp[9];
            for (uint8_t i = decimals; i > 0; --i) {
                tmp[i - 1] = static_cast<char>('0' + (frac % 10u));
                frac /= 10u;
            }
            for (uint8_t i = 0; i < decimals; ++i) push_char(tmp[i]);
        }
    }
    // 最小桁数まで左に空白を詰める (数値断片用)。
    // 断片の開始位置 start から現在の長さで桁数を数える。
    void pad_left(size_t start, uint8_t min_width) {
        const size_t cur = len - start;
        if (cur >= min_width) return;
        const size_t pad = min_width - cur;
        if (len + pad > Cap) { ok = false; return; }
        memmove(buf + start + pad, buf + start, cur + 1);
        for (size_t i = 0; i < pad; ++i) buf[start + i] = ' ';
        len = static_cast<uint8_t>(len + pad);
    }
};

// フィールドキャッシュ。FieldCount=0 では実体を持たない (RAM 0)。
template <size_t FieldCount, size_t FieldChars>
struct FieldCache {
    char text[FieldCount][FieldChars + 1];
    int16_t x[FieldCount];
    int16_t y[FieldCount];
    uint16_t fg[FieldCount];
    uint16_t bg[FieldCount];
    bool valid[FieldCount];
    FieldCache() {
        for (size_t i = 0; i < FieldCount; ++i) {
            text[i][0] = '\0';
            x[i] = 0; y[i] = 0; fg[i] = 0; bg[i] = 0;
            valid[i] = false;
        }
    }
};
template <size_t FieldChars>
struct FieldCache<0, FieldChars> {};

// C++11 には if constexpr が無いため、FieldCount=0 の経路は
// タグディスパッチで分ける (キャッシュ実体を持たないため)。
template <bool B>
struct BoolTag {};

}  // namespace detail

template <typename Driver, size_t FieldCount = 0,
          size_t FieldChars = 16>
class Display {
public:
    explicit Display(Driver &driver)
        : driver_(driver), initialized_(false), state_(goodbit),
          last_error_(Error::None), default_fg_(color::White),
          default_bg_(color::Black) {}

    // 初期化して背景色で全面塗り。失敗時は false を返し
    // ストリーム状態は汚れない (再試行可能)。
    bool begin(uint16_t bg_color) {
        if (!driver_.begin()) {
            last_error_ = Error::Driver;
            initialized_ = false;
            return false;
        }
        initialized_ = true;
        default_bg_ = bg_color;
        driver_.fill_rect(0, 0, driver_.width(), driver_.height(),
                          bg_color);
        invalidate_all();
        return true;
    }

    bool initialized() const { return initialized_; }
    int16_t width() const { return driver_.width(); }
    int16_t height() const { return driver_.height(); }
    Driver &driver() { return driver_; }

    // 全面塗り直し。フィールドキャッシュは無効化する
    // (次回 field は必ず再描画。消去矩形は描かない)。
    bool clear_screen(uint16_t bg_color) {
        if (!check_ready()) return false;
        default_bg_ = bg_color;
        driver_.fill_rect(0, 0, driver_.width(), driver_.height(),
                          bg_color);
        invalidate_all();
        return true;
    }

    // 矩形塗り (画面内へクリップ)。完全な画面外・サイズ0以下は
    // fail (OutOfRange)。バー等のプリミティブが使う。
    bool fill_rect(int16_t x, int16_t y, int16_t w, int16_t h,
                   uint16_t c) {
        if (!check_ready()) return false;
        if (w <= 0 || h <= 0) return set_fail(Error::OutOfRange);
        const int16_t sw = driver_.width();
        const int16_t sh = driver_.height();
        if (x >= sw || y >= sh || x + w <= 0 || y + h <= 0)
            return set_fail(Error::OutOfRange);
        if (x < 0) { w = static_cast<int16_t>(w + x); x = 0; }
        if (y < 0) { h = static_cast<int16_t>(h + y); y = 0; }
        if (x + w > sw) w = static_cast<int16_t>(sw - x);
        if (y + h > sh) h = static_cast<int16_t>(sh - y);
        driver_.fill_rect(x, y, w, h, c);
        return true;
    }

    void set_default_colors(uint16_t fg_c, uint16_t bg_c) {
        default_fg_ = fg_c;
        default_bg_ = bg_c;
    }

    // ---- 状態 (他 Stream と統一) ----
    int state() const { return state_; }
    bool good() const { return state_ == goodbit; }
    bool fail() const { return (state_ & failbit) != 0; }
    explicit operator bool() const { return good(); }
    bool operator!() const { return fail(); }
    Error last_error() const { return last_error_; }
    // 状態のみリセット。フィールドキャッシュ・画面は変えない。
    void clear() {
        state_ = goodbit;
        last_error_ = Error::None;
    }

    // ---- cursor: 即時描画ストリーム ----
    class Cursor {
    public:
        Cursor(Display &d, int16_t x, int16_t y)
            : d_(d), x_(x), y_(y), fg_(d.default_fg_),
              bg_(d.default_bg_), min_width_(0), hex_(false) {}

        Cursor &operator<<(FgManip m) { fg_ = m.color; return *this; }
        Cursor &operator<<(BgManip m) { bg_ = m.color; return *this; }
        Cursor &operator<<(WidthManip m) {
            min_width_ = m.width; return *this;
        }
        Cursor &operator<<(HexManip m) { hex_ = m.on; return *this; }
        Cursor &operator<<(const char *s) { return emit_str(s); }
        Cursor &operator<<(char c) {
            char tmp[2] = {c, '\0'};
            return emit_str(tmp);
        }
        Cursor &operator<<(int v) { return emit_int(v); }
        Cursor &operator<<(unsigned int v) { return emit_uint(v); }
        Cursor &operator<<(long v) {
            if (v > 2147483647L || v < -2147483647L - 1L)
                return emit_overflow();
            return emit_int(static_cast<int32_t>(v));
        }
        Cursor &operator<<(unsigned long v) {
            if (v > 4294967295UL) return emit_overflow();
            return emit_uint(static_cast<uint32_t>(v));
        }
        Cursor &operator<<(Fixed f) {
            detail::FmtBuf<24> b;
            b.push_fixed(f.scaled, f.decimals);
            return emit_buf(b);
        }
        Cursor &operator<<(FloatVal f) {
            detail::FmtBuf<24> b;
            format_float(b, f);
            return emit_buf(b);
        }

    private:
        Cursor &emit_overflow() {
            d_.set_fail(Error::Overflow);
            return *this;
        }
        Cursor &emit_int(int32_t v) {
            detail::FmtBuf<24> b;
            b.push_int(v, hex_);
            return emit_buf(b);
        }
        Cursor &emit_uint(uint32_t v) {
            detail::FmtBuf<24> b;
            b.push_uint(v, hex_);
            return emit_buf(b);
        }
        Cursor &emit_str(const char *s) {
            detail::FmtBuf<64> b;
            b.push_str(s);
            return emit_buf(b);
        }
        template <size_t Cap>
        Cursor &emit_buf(detail::FmtBuf<Cap> &b) {
            if (min_width_ > 0) b.pad_left(0, min_width_);
            min_width_ = 0;  // width は次の断片にだけ効く
            if (!b.ok) return emit_overflow();
            if (!d_.check_ready()) return *this;
            if (x_ < 0 || y_ < 0 || x_ >= d_.driver_.width() ||
                y_ >= d_.driver_.height()) {
                d_.set_fail(Error::OutOfRange);
                return *this;
            }
            if (b.len == 0) return *this;
            d_.driver_.draw_text(x_, y_, b.buf, fg_, bg_);
            x_ = static_cast<int16_t>(
                x_ + d_.driver_.text_width(b.buf));
            return *this;
        }
        Display &d_;
        int16_t x_, y_;
        uint16_t fg_, bg_;
        uint8_t min_width_;
        bool hex_;
    };

    Cursor cursor(int16_t x, int16_t y) { return Cursor(*this, x, y); }

    // ---- field: 差分描画フィールド (opt-in キャッシュ) ----
    // 戻り値は一時オブジェクトとして使うこと。<< で文字列を
    // 組み立て、式の終わり (デストラクタ) で前回と比較して
    // 変わったときだけ消去＋描画する。
    class Field {
    public:
        Field(Display &d, size_t index, int16_t x, int16_t y)
            : d_(d), index_(index), x_(x), y_(y),
              fg_(d.default_fg_), bg_(d.default_bg_),
              min_width_(0), hex_(false), committed_(false) {}
        Field(const Field &) = delete;
        Field &operator=(const Field &) = delete;
        // 戻り値用ムーブ (C++11 では elision だけでは足りない)。
        // 確定責任はムーブ先へ移り、元は確定しない。
        Field(Field &&o)
            : d_(o.d_), index_(o.index_), x_(o.x_), y_(o.y_),
              fg_(o.fg_), bg_(o.bg_), min_width_(o.min_width_),
              hex_(o.hex_), committed_(o.committed_), buf_(o.buf_) {
            o.committed_ = true;
        }
        ~Field() { commit(); }

        Field &operator<<(FgManip m) { fg_ = m.color; return *this; }
        Field &operator<<(BgManip m) { bg_ = m.color; return *this; }
        Field &operator<<(WidthManip m) {
            min_width_ = m.width; return *this;
        }
        Field &operator<<(HexManip m) { hex_ = m.on; return *this; }
        Field &operator<<(const char *s) {
            const size_t start = buf_.len;
            buf_.push_str(s);
            return after_fragment(start);
        }
        Field &operator<<(char c) {
            const size_t start = buf_.len;
            buf_.push_char(c);
            return after_fragment(start);
        }
        Field &operator<<(int v) {
            const size_t start = buf_.len;
            buf_.push_int(v, hex_);
            return after_fragment(start);
        }
        Field &operator<<(unsigned int v) {
            const size_t start = buf_.len;
            buf_.push_uint(v, hex_);
            return after_fragment(start);
        }
        Field &operator<<(long v) {
            if (v > 2147483647L || v < -2147483647L - 1L) {
                buf_.ok = false;
                return *this;
            }
            const size_t start = buf_.len;
            buf_.push_int(static_cast<int32_t>(v), hex_);
            return after_fragment(start);
        }
        Field &operator<<(unsigned long v) {
            if (v > 4294967295UL) { buf_.ok = false; return *this; }
            const size_t start = buf_.len;
            buf_.push_uint(static_cast<uint32_t>(v), hex_);
            return after_fragment(start);
        }
        Field &operator<<(Fixed f) {
            const size_t start = buf_.len;
            buf_.push_fixed(f.scaled, f.decimals);
            return after_fragment(start);
        }
        Field &operator<<(FloatVal f) {
            const size_t start = buf_.len;
            format_float(buf_, f);
            return after_fragment(start);
        }

        // 明示確定も可能 (二重確定はしない)。
        void commit() {
            if (committed_) return;
            committed_ = true;
            d_.commit_field(index_, x_, y_, fg_, bg_, buf_);
        }

    private:
        Field &after_fragment(size_t start) {
            if (min_width_ > 0) buf_.pad_left(start, min_width_);
            min_width_ = 0;
            return *this;
        }
        Display &d_;
        size_t index_;
        int16_t x_, y_;
        uint16_t fg_, bg_;
        uint8_t min_width_;
        bool hex_;
        bool committed_;
        detail::FmtBuf<FieldChars> buf_;
    };

    Field field(size_t index, int16_t x, int16_t y) {
        return Field(*this, index, x, y);
    }

    // キャッシュ無効化 (外部で画面を消した後など)。
    // 次回 field は消去矩形なしで必ず再描画する。
    void invalidate_field(size_t index) {
        invalidate_field_impl(index,
                              detail::BoolTag<(FieldCount > 0)>());
    }
    void invalidate_all() {
        invalidate_all_impl(detail::BoolTag<(FieldCount > 0)>());
    }

private:
    void invalidate_field_impl(size_t index, detail::BoolTag<true>) {
        if (index < FieldCount) cache_.valid[index] = false;
    }
    void invalidate_field_impl(size_t, detail::BoolTag<false>) {}
    void invalidate_all_impl(detail::BoolTag<true>) {
        for (size_t i = 0; i < FieldCount; ++i)
            cache_.valid[i] = false;
    }
    void invalidate_all_impl(detail::BoolTag<false>) {}

    bool check_ready() {
        if (initialized_) return true;
        return set_fail(Error::NotInitialized);
    }
    bool set_fail(Error e) {
        state_ |= failbit;
        last_error_ = e;
        return false;
    }

    template <size_t Cap>
    void commit_field(size_t index, int16_t x, int16_t y,
                      uint16_t fg_c, uint16_t bg_c,
                      detail::FmtBuf<Cap> &buf) {
        if (index >= FieldCount) {
            set_fail(Error::OutOfRange);
            return;
        }
        commit_field_impl(index, x, y, fg_c, bg_c, buf,
                          detail::BoolTag<(FieldCount > 0)>());
    }

    template <size_t Cap>
    void commit_field_impl(size_t, int16_t, int16_t, uint16_t,
                           uint16_t, detail::FmtBuf<Cap> &,
                           detail::BoolTag<false>) {
        // FieldCount=0 では index チェックで必ず弾かれるため到達不能
    }

    template <size_t Cap>
    void commit_field_impl(size_t index, int16_t x, int16_t y,
                           uint16_t fg_c, uint16_t bg_c,
                           detail::FmtBuf<Cap> &buf,
                           detail::BoolTag<true>) {
        if (!buf.ok) {  // 容量あふれ: 描かず、キャッシュも不変
            set_fail(Error::Overflow);
            return;
        }
        if (!check_ready()) return;
        if (x < 0 || y < 0 || x >= driver_.width() ||
            y >= driver_.height()) {
            set_fail(Error::OutOfRange);
            return;
        }
        // 差分判定: 文字列・位置・色が全部同じなら何もしない
        if (cache_.valid[index] && cache_.x[index] == x &&
            cache_.y[index] == y && cache_.fg[index] == fg_c &&
            cache_.bg[index] == bg_c &&
            strcmp(cache_.text[index], buf.buf) == 0) {
            return;
        }
        if (cache_.valid[index]) {
            // 残像消去: 旧位置で旧/新の広い方を背景色で塗る。
            // 位置が変わった場合も旧位置を消す。
            const int16_t old_w = driver_.text_width(cache_.text[index]);
            const int16_t new_w = driver_.text_width(buf.buf);
            const int16_t erase_w = old_w > new_w ? old_w : new_w;
            if (erase_w > 0) {
                driver_.fill_rect(cache_.x[index], cache_.y[index],
                                  erase_w, driver_.line_height(),
                                  bg_c);
            }
        }
        if (buf.len > 0)
            driver_.draw_text(x, y, buf.buf, fg_c, bg_c);
        memcpy(cache_.text[index], buf.buf, buf.len + 1);
        cache_.x[index] = x;
        cache_.y[index] = y;
        cache_.fg[index] = fg_c;
        cache_.bg[index] = bg_c;
        cache_.valid[index] = true;
    }

    // float -> 固定小数文字列。fval() を使ったときだけ実体化。
    template <size_t Cap>
    static void format_float(detail::FmtBuf<Cap> &b, FloatVal f) {
        if (f.decimals > 6) { b.ok = false; return; }
        float scale = 1.0f;
        for (uint8_t i = 0; i < f.decimals; ++i) scale *= 10.0f;
        const float scaled = f.value * scale;
        // int32 範囲外・NaN はあふれとして明示する
        if (!(scaled > -2147483648.0f && scaled < 2147483648.0f)) {
            b.ok = false;
            return;
        }
        int32_t v = static_cast<int32_t>(
            scaled >= 0.0f ? scaled + 0.5f : scaled - 0.5f);
        b.push_fixed(v, f.decimals);
    }

    Driver &driver_;
    bool initialized_;
    int state_;
    Error last_error_;
    uint16_t default_fg_;
    uint16_t default_bg_;
    detail::FieldCache<FieldCount, FieldChars> cache_;
};

}  // namespace tftstream

#endif  // TFTSTREAM_H
