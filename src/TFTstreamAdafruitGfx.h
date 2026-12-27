// TFTstreamAdafruitGfx.h - Adafruit_GFX アダプタ (opt-in)
// Adafruit_GFX 系ドライバ (Adafruit_ILI9341 / ST7789 等) を
// TFTstream のドライバ概念に適合させる薄い層。描画の意味論
// (差分・フォーマット・状態) はコアの担当で、ここは写像だけ。
//
// 使い方:
//   #include <Adafruit_ILI9341.h>
//   #include "TFTstream.h"
//   #include "TFTstreamAdafruitGfx.h"
//
//   Adafruit_ILI9341 tft(TFT_CS, TFT_DC);
//   tftstream::AdafruitGfxDriver<Adafruit_ILI9341> drv(tft);
//   tftstream::Display<
//       tftstream::AdafruitGfxDriver<Adafruit_ILI9341>, 4, 16>
//       screen(drv);
//   tft.begin();                 // 実初期化はデバイス固有なので
//   screen.begin(tftstream::color::Black);  // 利用側で先に行う
//
// 注意:
// - 実ライブラリでのコンパイル・実機確認は未実施 (検証層②③)。
//   ホストでは tests/mock_adafruit/ のモックヘッダに対する
//   構文確認まで。実機確認時に API 差異があればここだけ直す。
// - begin() は常に true を返す。デバイス固有の初期化
//   (tft.begin()、回転、バックライト) は利用側の責務。
//   初期化失敗を検出できるドライバでは、ラッパ側で
//   begin() の戻り値に反映すること。
// - 色は RGB565 前提 (Adafruit_GFX の標準)。draw_text は
//   setTextColor(fg, bg) で背景付き描画にするため、文字の
//   背景矩形も塗られる (残像消去の矩形塗りと二重になるが、
//   可変幅フォントでの消し残しを防ぐ側に倒す)。
// - TFT_eSPI / LovyanGFX 用アダプタは未実装。同じドライバ概念
//   (begin/width/height/fill_rect/draw_text/text_width/
//   line_height) への写像を1枚追加する形を想定 (README 参照)。
#ifndef TFTSTREAM_ADAFRUIT_GFX_H
#define TFTSTREAM_ADAFRUIT_GFX_H

#include <Adafruit_GFX.h>

#include <stdint.h>

#include "TFTstream.h"

namespace tftstream {

template <typename Gfx>
struct AdafruitGfxDriver {
    Gfx &gfx;

    explicit AdafruitGfxDriver(Gfx &g) : gfx(g) {}

    bool begin() { return true; }  // 実初期化は利用側 (上記参照)
    int16_t width() const { return static_cast<int16_t>(gfx.width()); }
    int16_t height() const {
        return static_cast<int16_t>(gfx.height());
    }

    void fill_rect(int16_t x, int16_t y, int16_t w, int16_t h,
                   uint16_t color565) {
        gfx.fillRect(x, y, w, h, color565);
    }

    void draw_text(int16_t x, int16_t y, const char *text,
                   uint16_t fg565, uint16_t bg565) {
        gfx.setCursor(x, y);
        gfx.setTextColor(fg565, bg565);
        gfx.print(text);
    }

    int16_t text_width(const char *text) {
        int16_t x1 = 0, y1 = 0;
        uint16_t w = 0, h = 0;
        gfx.getTextBounds(text, 0, 0, &x1, &y1, &w, &h);
        return static_cast<int16_t>(w);
    }

    int16_t line_height() {
        int16_t x1 = 0, y1 = 0;
        uint16_t w = 0, h = 0;
        gfx.getTextBounds("Ag", 0, 0, &x1, &y1, &w, &h);
        return static_cast<int16_t>(h);
    }
};

}  // namespace tftstream

#endif  // TFTSTREAM_ADAFRUIT_GFX_H
