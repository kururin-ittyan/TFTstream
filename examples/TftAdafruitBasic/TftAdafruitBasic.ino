// TFTstream 最小スケッチ (Adafruit_ILI9341 想定、プレースホルダ)
// 注意: 実ライブラリでのコンパイル・実機確認は未実施 (層②③)。
// ピン番号・画面サイズは手元のボードに合わせて変更すること。
// 必要ライブラリ: Adafruit_GFX, Adafruit_ILI9341 (Library Manager)
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <SPI.h>

#include "TFTstream.h"
#include "TFTstreamAdafruitGfx.h"
#include "TFTstreamBar.h"

// プレースホルダ: 手元の配線に合わせて変更する
#define TFT_CS 10
#define TFT_DC 9
#define TFT_RST 8

static Adafruit_ILI9341 tft(TFT_CS, TFT_DC, TFT_RST);
static tftstream::AdafruitGfxDriver<Adafruit_ILI9341> drv(tft);
static tftstream::Display<
    tftstream::AdafruitGfxDriver<Adafruit_ILI9341>, 2, 16>
    screen(drv);
static uint32_t last_ms = 0;
static int16_t counter = 0;

void setup() {
    tft.begin();  // デバイス固有初期化は利用側 (アダプタ参照)
    tft.setRotation(0);
    screen.begin(tftstream::color::Black);
    screen.cursor(0, 0) << tftstream::fg(tftstream::color::White)
                        << "TFTstream";
}

void loop() {
    const uint32_t now = millis();
    if (now - last_ms >= 1000) {
        last_ms = now;
        // 差分フィールド: 同値なら再描画しない
        screen.field(0, 0, 16) << "count=" << counter;
        screen.field(1, 0, 24) << "temp="
                               << tftstream::fixed(235, 1) << "C";
        tftstream::draw_bar(screen, 0, 40, 100, 10, counter % 101,
                            tftstream::color::Green,
                            tftstream::color::Gray);
        ++counter;
    }
}
