// Adafruit_GFX.h (モック) - アダプタのホスト構文確認用。
// 実ライブラリではない。アダプタが使うメソッドだけを、
// 呼び出し記録付きで用意する。文字幅は 6px/文字、行高 8px の
// 固定幅フォント想定。
#ifndef MOCK_ADAFRUIT_GFX_H
#define MOCK_ADAFRUIT_GFX_H

#include <stdint.h>
#include <string.h>

class Adafruit_GFX {
public:
    Adafruit_GFX(int16_t w, int16_t h)
        : cursor_x(0), cursor_y(0), text_fg(0), text_bg(0),
          fill_calls(0), print_calls(0), w_(w), h_(h) {
        last_print[0] = '\0';
    }
    int16_t width() const { return w_; }
    int16_t height() const { return h_; }
    void fillRect(int16_t, int16_t, int16_t, int16_t, uint16_t) {
        ++fill_calls;
    }
    void setCursor(int16_t x, int16_t y) {
        cursor_x = x;
        cursor_y = y;
    }
    void setTextColor(uint16_t fg, uint16_t bg) {
        text_fg = fg;
        text_bg = bg;
    }
    void print(const char *s) {
        ++print_calls;
        strncpy(last_print, s, sizeof(last_print) - 1);
        last_print[sizeof(last_print) - 1] = '\0';
    }
    void getTextBounds(const char *s, int16_t, int16_t, int16_t *x1,
                       int16_t *y1, uint16_t *w, uint16_t *h) {
        *x1 = 0;
        *y1 = 0;
        *w = static_cast<uint16_t>(strlen(s) * 6);
        *h = 8;
    }

    int16_t cursor_x, cursor_y;
    uint16_t text_fg, text_bg;
    int fill_calls;
    int print_calls;
    char last_print[64];

private:
    int16_t w_, h_;
};

#endif
