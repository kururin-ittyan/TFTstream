// Adafruit アダプタのホスト構文確認 (実ライブラリではない)。
// ビルド: g++ -std=c++11 -Wall -Wextra -Werror -I../../src -I. adapter_syntax_test.cpp
#include <stdio.h>
#include <string.h>

#include "TFTstream.h"
#include "TFTstreamAdafruitGfx.h"

int main() {
    Adafruit_GFX gfx(240, 320);
    tftstream::AdafruitGfxDriver<Adafruit_GFX> drv(gfx);
    tftstream::Display<tftstream::AdafruitGfxDriver<Adafruit_GFX>,
                       2, 16>
        screen(drv);
    if (!screen.begin(tftstream::color::Black)) return 1;
    screen.cursor(0, 0) << tftstream::fg(tftstream::color::White)
                        << "Temp " << 23;
    screen.field(0, 0, 16) << "T=" << tftstream::fixed(235, 1);
    const int prints = gfx.print_calls;
    screen.field(0, 0, 16) << "T=" << tftstream::fixed(235, 1);
    if (gfx.print_calls != prints) {
        printf("FAIL: diff field redrew same value\n");
        return 1;
    }
    if (strcmp(gfx.last_print, "T=23.5") != 0) {
        printf("FAIL: last_print=%s\n", gfx.last_print);
        return 1;
    }
    if (!screen.good()) return 1;
    printf("adapter syntax ok (prints=%d fills=%d)\n",
           gfx.print_calls, gfx.fill_calls);
    return 0;
}
