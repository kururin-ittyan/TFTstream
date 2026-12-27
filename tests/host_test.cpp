// TFTstream ホストテスト (モックドライバで描画呼び出しを記録)
// ビルド: g++ -std=c++11 -Wall -Wextra -Werror -I../src host_test.cpp
#include <stdio.h>
#include <string.h>

#include "TFTstream.h"
#include "TFTstreamBar.h"

static int checks = 0;
static int failures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        ++checks;                                                       \
        if (!(cond)) {                                                  \
            ++failures;                                                 \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
        }                                                               \
    } while (0)

// モックドライバ: 固定幅フォント 6px/文字、行高 8px 想定。
struct MockDriver {
    bool begin_ok;
    int begin_calls;
    int fill_calls;
    int text_calls;
    int16_t last_fill_x, last_fill_y, last_fill_w, last_fill_h;
    uint16_t last_fill_color;
    int16_t last_text_x, last_text_y;
    uint16_t last_fg, last_bg;
    char last_text[80];
    // 描画履歴 (x座標の前進確認用に直近4件)
    int16_t text_x_hist[4];
    char text_hist[4][80];

    MockDriver()
        : begin_ok(true), begin_calls(0), fill_calls(0), text_calls(0),
          last_fill_x(0), last_fill_y(0), last_fill_w(0),
          last_fill_h(0), last_fill_color(0), last_text_x(0),
          last_text_y(0), last_fg(0), last_bg(0) {
        last_text[0] = '\0';
    }
    bool begin() {
        ++begin_calls;
        return begin_ok;
    }
    int16_t width() const { return 240; }
    int16_t height() const { return 320; }
    void fill_rect(int16_t x, int16_t y, int16_t w, int16_t h,
                   uint16_t c) {
        ++fill_calls;
        last_fill_x = x; last_fill_y = y;
        last_fill_w = w; last_fill_h = h;
        last_fill_color = c;
    }
    void draw_text(int16_t x, int16_t y, const char *text,
                   uint16_t fg, uint16_t bg) {
        if (text_calls < 4) {
            text_x_hist[text_calls] = x;
            strncpy(text_hist[text_calls], text, 79);
            text_hist[text_calls][79] = '\0';
        }
        ++text_calls;
        last_text_x = x; last_text_y = y;
        last_fg = fg; last_bg = bg;
        strncpy(last_text, text, sizeof(last_text) - 1);
        last_text[sizeof(last_text) - 1] = '\0';
    }
    int16_t text_width(const char *text) {
        return static_cast<int16_t>(strlen(text) * 6);
    }
    int16_t line_height() { return 8; }
};

using tftstream::Display;
using tftstream::Error;

static void test_begin_and_uninitialized() {
    MockDriver drv;
    Display<MockDriver, 2, 16> screen(drv);
    // 未初期化描画は fail
    screen.cursor(0, 0) << "x";
    CHECK(screen.fail());
    CHECK(screen.last_error() == Error::NotInitialized);
    CHECK(drv.text_calls == 0);
    screen.clear();
    CHECK(screen.good());

    // 初期化失敗: false、状態は汚れない、再試行できる
    drv.begin_ok = false;
    CHECK(!screen.begin(tftstream::color::Black));
    CHECK(screen.good());
    CHECK(screen.last_error() == Error::Driver);
    CHECK(!screen.initialized());
    drv.begin_ok = true;
    CHECK(screen.begin(tftstream::color::Black));
    CHECK(screen.initialized());
    CHECK(drv.fill_calls == 1);  // 全面塗り
    CHECK(drv.last_fill_w == 240 && drv.last_fill_h == 320);
}

static void test_cursor_stream() {
    MockDriver drv;
    Display<MockDriver, 2, 16> screen(drv);
    screen.begin(tftstream::color::Black);
    drv.text_calls = 0;

    screen.cursor(0, 0) << "Temp " << 23 << "C";
    CHECK(screen.good());
    CHECK(drv.text_calls == 3);
    CHECK(strcmp(drv.text_hist[0], "Temp ") == 0);
    CHECK(strcmp(drv.text_hist[1], "23") == 0);
    CHECK(strcmp(drv.text_hist[2], "C") == 0);
    // x 前進: "Temp "=5文字*6=30, "23"=12
    CHECK(drv.text_x_hist[0] == 0);
    CHECK(drv.text_x_hist[1] == 30);
    CHECK(drv.text_x_hist[2] == 42);

    // 負数・ゼロ・INT32_MIN 相当 (long 経由)
    screen.cursor(0, 8) << -5;
    CHECK(strcmp(drv.last_text, "-5") == 0);
    screen.cursor(0, 8) << 0;
    CHECK(strcmp(drv.last_text, "0") == 0);
    screen.cursor(0, 8) << -2147483647L - 1L;
    CHECK(strcmp(drv.last_text, "-2147483648") == 0);
    screen.cursor(0, 8) << 4294967295UL;
    CHECK(strcmp(drv.last_text, "4294967295") == 0);
    CHECK(screen.good());

    // 固定小数 (float なし)
    screen.cursor(0, 16) << tftstream::fixed(235, 1);
    CHECK(strcmp(drv.last_text, "23.5") == 0);
    screen.cursor(0, 16) << tftstream::fixed(-5, 2);
    CHECK(strcmp(drv.last_text, "-0.05") == 0);
    screen.cursor(0, 16) << tftstream::fixed(100, 0);
    CHECK(strcmp(drv.last_text, "100") == 0);

    // float opt-in (四捨五入、-0.0 回避)
    screen.cursor(0, 24) << tftstream::fval(23.56f, 1);
    CHECK(strcmp(drv.last_text, "23.6") == 0);
    screen.cursor(0, 24) << tftstream::fval(-0.04f, 1);
    CHECK(strcmp(drv.last_text, "0.0") == 0);
    screen.cursor(0, 24) << tftstream::fval(-2.5f, 0);
    CHECK(strcmp(drv.last_text, "-3") == 0);

    // 色マニピュレータ
    screen.cursor(0, 32) << tftstream::fg(tftstream::color::Red)
                         << tftstream::bg(tftstream::color::Blue)
                         << "warn";
    CHECK(drv.last_fg == tftstream::color::Red);
    CHECK(drv.last_bg == tftstream::color::Blue);

    // width (右寄せ) は次の断片だけに効く
    screen.cursor(0, 40) << tftstream::width(4) << 7 << 7;
    CHECK(strcmp(drv.text_hist[0], "Temp ") == 0);  // 履歴は不変
    CHECK(strcmp(drv.last_text, "7") == 0);
    // 直前断片が "   7" だったことは text_calls 経由で間接確認:
    // width 付き断片の幅 24px 分 x が進んでいる
    CHECK(drv.last_text_x == 24);

    // hex / dec
    screen.cursor(0, 48) << tftstream::hex() << 255
                         << tftstream::dec() << 255;
    CHECK(strcmp(drv.last_text, "255") == 0);
    CHECK(drv.last_text_x == 12);  // "FF" の幅

    // char
    screen.cursor(0, 56) << 'A';
    CHECK(strcmp(drv.last_text, "A") == 0);
    CHECK(screen.good());
}

static void test_cursor_overflow_and_range() {
    MockDriver drv;
    Display<MockDriver, 2, 16> screen(drv);
    screen.begin(tftstream::color::Black);
    drv.text_calls = 0;

    // 長すぎる文字列断片 (64文字超) は切らずに fail、描かない
    char long_str[80];
    memset(long_str, 'a', 79);
    long_str[79] = '\0';
    screen.cursor(0, 0) << long_str;
    CHECK(screen.fail());
    CHECK(screen.last_error() == Error::Overflow);
    CHECK(drv.text_calls == 0);
    screen.clear();

    // 画面外開始は fail
    screen.cursor(240, 0) << "x";
    CHECK(screen.fail());
    CHECK(screen.last_error() == Error::OutOfRange);
    screen.clear();
    screen.cursor(0, -1) << "x";
    CHECK(screen.fail());
    screen.clear();

    // 右端はみ出しは描く (ドライバクリップ前提)
    screen.cursor(238, 0) << "hello";
    CHECK(screen.good());
    CHECK(drv.text_calls == 1);
}

static void test_field_diff() {
    MockDriver drv;
    Display<MockDriver, 2, 16> screen(drv);
    screen.begin(tftstream::color::Black);
    drv.text_calls = 0;
    drv.fill_calls = 0;

    // 初回は描画のみ (消去なし)
    screen.field(0, 0, 16) << "T=" << tftstream::fixed(235, 1);
    CHECK(drv.text_calls == 1);
    CHECK(strcmp(drv.last_text, "T=23.5") == 0);
    CHECK(drv.fill_calls == 0);

    // 同値は再描画しない (ドライバを一切呼ばない)
    screen.field(0, 0, 16) << "T=" << tftstream::fixed(235, 1);
    CHECK(drv.text_calls == 1);
    CHECK(drv.fill_calls == 0);
    CHECK(screen.good());

    // 変化したら消去矩形＋再描画。旧 "T=23.5"(36px) vs
    // 新 "T=9.0"(30px) で広い方 36px を行高 8px 塗る
    screen.field(0, 0, 16) << "T=" << tftstream::fixed(90, 1);
    CHECK(drv.fill_calls == 1);
    CHECK(drv.last_fill_x == 0 && drv.last_fill_y == 16);
    CHECK(drv.last_fill_w == 36 && drv.last_fill_h == 8);
    CHECK(drv.last_fill_color == tftstream::color::Black);
    CHECK(drv.text_calls == 2);
    CHECK(strcmp(drv.last_text, "T=9.0") == 0);

    // 色だけ変わっても再描画する
    screen.field(0, 0, 16) << tftstream::fg(tftstream::color::Red)
                           << "T=" << tftstream::fixed(90, 1);
    CHECK(drv.text_calls == 3);
    CHECK(drv.last_fg == tftstream::color::Red);
    // 同じ色・同値なら再描画しない
    screen.field(0, 0, 16) << tftstream::fg(tftstream::color::Red)
                           << "T=" << tftstream::fixed(90, 1);
    CHECK(drv.text_calls == 3);

    // 位置が変わったら旧位置を消して新位置へ
    screen.field(0, 10, 24) << tftstream::fg(tftstream::color::Red)
                            << "T=" << tftstream::fixed(90, 1);
    CHECK(drv.last_fill_x == 0 && drv.last_fill_y == 16);
    CHECK(drv.last_text_x == 10 && drv.last_text_y == 24);

    // 別フィールドは独立
    screen.field(1, 0, 32) << "H=40";
    CHECK(strcmp(drv.last_text, "H=40") == 0);
    const int tc = drv.text_calls;
    screen.field(1, 0, 32) << "H=40";
    CHECK(drv.text_calls == tc);

    // invalidate 後は同値でも再描画 (消去矩形なし)
    const int fc = drv.fill_calls;
    screen.invalidate_field(1);
    screen.field(1, 0, 32) << "H=40";
    CHECK(drv.text_calls == tc + 1);
    CHECK(drv.fill_calls == fc);

    // clear_screen は全面塗り＋全無効化
    screen.clear_screen(tftstream::color::Blue);
    CHECK(drv.last_fill_w == 240);
    const int tc2 = drv.text_calls;
    screen.field(1, 0, 32) << "H=40";
    CHECK(drv.text_calls == tc2 + 1);
    CHECK(screen.good());
}

static void test_field_overflow_and_range() {
    MockDriver drv;
    Display<MockDriver, 2, 8> screen(drv);  // 8文字まで
    screen.begin(tftstream::color::Black);
    drv.text_calls = 0;

    screen.field(0, 0, 0) << "12345678";  // ちょうど収まる
    CHECK(screen.good());
    CHECK(drv.text_calls == 1);

    // あふれ: 描かず fail、キャッシュは前のまま
    screen.field(0, 0, 0) << "123456789";
    CHECK(screen.fail());
    CHECK(screen.last_error() == Error::Overflow);
    CHECK(drv.text_calls == 1);
    screen.clear();
    // キャッシュ不変なので同値は再描画なし
    screen.field(0, 0, 0) << "12345678";
    CHECK(drv.text_calls == 1);
    CHECK(screen.good());

    // フィールド番号範囲外
    screen.field(2, 0, 0) << "x";
    CHECK(screen.fail());
    CHECK(screen.last_error() == Error::OutOfRange);
    screen.clear();

    // width パディング込みであふれる場合も fail
    screen.field(1, 0, 8) << tftstream::width(10) << 7;
    CHECK(screen.fail());
    CHECK(screen.last_error() == Error::Overflow);
    screen.clear();

    // FieldCount=0 の Display でも cursor は使える (キャッシュ0)
    Display<MockDriver> plain(drv);
    plain.begin(tftstream::color::Black);
    plain.cursor(0, 0) << "ok";
    CHECK(plain.good());
    plain.field(0, 0, 0) << "x";  // フィールド無しは範囲外
    CHECK(plain.fail());
}

static void test_bar() {
    MockDriver drv;
    Display<MockDriver, 0> screen(drv);
    screen.begin(tftstream::color::Black);
    drv.fill_calls = 0;

    // 0%: 背景のみ
    CHECK(tftstream::draw_bar(screen, 0, 0, 100, 10, 0,
                              tftstream::color::Green,
                              tftstream::color::Gray));
    CHECK(drv.fill_calls == 1);
    CHECK(drv.last_fill_color == tftstream::color::Gray);

    // 50%: 背景＋50px
    CHECK(tftstream::draw_bar(screen, 0, 0, 100, 10, 50,
                              tftstream::color::Green,
                              tftstream::color::Gray));
    CHECK(drv.last_fill_w == 50);
    CHECK(drv.last_fill_color == tftstream::color::Green);

    // 100%: 全幅
    CHECK(tftstream::draw_bar(screen, 0, 0, 100, 10, 100,
                              tftstream::color::Green,
                              tftstream::color::Gray));
    CHECK(drv.last_fill_w == 100);

    // 範囲外はクランプ (fail にしない)
    CHECK(tftstream::draw_bar(screen, 0, 0, 100, 10, 150,
                              tftstream::color::Green,
                              tftstream::color::Gray));
    CHECK(drv.last_fill_w == 100);
    CHECK(screen.good());
    const int fc = drv.fill_calls;
    CHECK(tftstream::draw_bar(screen, 0, 0, 100, 10, -20,
                              tftstream::color::Green,
                              tftstream::color::Gray));
    CHECK(drv.fill_calls == fc + 1);  // 背景のみ
    CHECK(screen.good());

    // 小さい割合でも最低1px
    CHECK(tftstream::draw_bar(screen, 0, 0, 100, 10, 1,
                              tftstream::color::Green,
                              tftstream::color::Gray));
    CHECK(drv.last_fill_w == 1);

    // サイズ0は fail
    CHECK(!tftstream::draw_bar(screen, 0, 0, 0, 10, 50,
                               tftstream::color::Green,
                               tftstream::color::Gray));
    CHECK(screen.fail());
    screen.clear();

    // 画面端クリップ
    CHECK(screen.fill_rect(230, 0, 50, 10, tftstream::color::Red));
    CHECK(drv.last_fill_w == 10);
    CHECK(screen.good());
}

int main() {
    test_begin_and_uninitialized();
    test_cursor_stream();
    test_cursor_overflow_and_range();
    test_field_diff();
    test_field_overflow_and_range();
    test_bar();
    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
