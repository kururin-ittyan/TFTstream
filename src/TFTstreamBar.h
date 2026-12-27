// TFTstreamBar.h - 水平バー描画 (opt-in プリミティブ)
// TFTstream.h のコアには入れず、include したときだけ乗る。
// フォントや他のプリミティブも同じく opt-in が原則。
#ifndef TFTSTREAM_BAR_H
#define TFTSTREAM_BAR_H

#include <stdint.h>

#include "TFTstream.h"

namespace tftstream {

// 水平バー: 背景矩形の上に percent% 分を前景色で塗る。
// 意味論:
// - percent は 0..100 にクランプする (UI の割合表示では
//   センサー値の振り切りで画面を壊さない方が実用的なため。
//   クランプしたこと自体は fail にしない)。
// - 塗り幅は四捨五入。percent>0 でも幅0に丸まる場合は
//   最低1px塗る (「少しある」が見えるように)。
// - サイズ0以下・完全な画面外・未初期化は Display::fill_rect
//   の意味論どおり fail で false を返す。
// - 差分描画はしない (毎回2矩形)。頻繁に更新する場合は
//   値が変わったときだけ呼ぶこと。SPI 転送は矩形2回分で、
//   テキスト再描画よりは軽い。
template <typename Driver, size_t FieldCount, size_t FieldChars>
bool draw_bar(Display<Driver, FieldCount, FieldChars> &screen,
              int16_t x, int16_t y, int16_t w, int16_t h,
              int16_t percent, uint16_t fg_color, uint16_t bg_color) {
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    if (!screen.fill_rect(x, y, w, h, bg_color)) return false;
    int32_t filled = (static_cast<int32_t>(w) * percent + 50) / 100;
    if (percent > 0 && filled == 0) filled = 1;
    if (filled > w) filled = w;
    if (filled > 0) {
        if (!screen.fill_rect(x, y, static_cast<int16_t>(filled), h,
                              fg_color))
            return false;
    }
    return true;
}

}  // namespace tftstream

#endif  // TFTSTREAM_BAR_H
