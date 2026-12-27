# TFTstream

[English](README.en.md)

Version **0.1.0**

> **実機未検証**: 実 TFT ディスプレイでの確認は未実施です。
> Adafruit_GFX アダプタも実ライブラリでは未確認で、ホスト上の
> モックヘッダ（`tests/mock_adafruit/`）に対する構文確認までです。
> TFT_eSPI / LovyanGFX 用アダプタは未実装です。検証範囲は
> ホストテストと Nano（モックドライバ）実コンパイルまでで、
> 実描画・配線・タイミングは未保証です。「検証状況」節を
> 必ず読んでください。

TFT ディスプレイへのテキスト・数値出力をストリーム風（`<<`）に
扱うドメイン層。既存描画ドライバ（TFT_eSPI / LovyanGFX /
Adafruit_GFX 等）をラップする方針で、差分描画（変わっていない
フィールドは再描画しない）の意味論と数値フォーマットを
Arduino 非依存のコアに置き、実ドライバは薄いアダプタに
閉じ込める。C++11 ヘッダオンリー、動的確保・仮想関数なし、
フルフレームバッファは持たない。フォントはドライバ側の責務で
コアに持ち込まない。

## 構成

| ファイル | 役割 |
| :--- | :--- |
| `src/TFTstream.h` | コア。cursor 即時描画、field 差分描画、固定長フォーマット（整数/固定小数/float opt-in）、マニピュレータ、状態語彙。Arduino 非依存 |
| `src/TFTstreamBar.h` | 水平バー描画（opt-in プリミティブ。include したときだけ乗る） |
| `src/TFTstreamAdafruitGfx.h` | Adafruit_GFX アダプタ（opt-in）。setCursor/setTextColor/print/fillRect/getTextBounds への薄い写像 |
| `examples/TftCoreMockNano/` | Nano + モックドライバ。コアの実コンパイル確認用 |
| `examples/TftAdafruitBasic/` | Adafruit_ILI9341 想定の最小スケッチ（プレースホルダ、実コンパイル未実施） |
| `tests/host_test.cpp` | モックドライバ（描画呼び出し記録）のホストテスト |
| `tests/mock_adafruit/` | Adafruit アダプタのホスト構文確認用モックヘッダ＋テスト（実ライブラリではない） |

## API

```cpp
#include <Adafruit_ILI9341.h>
#include "TFTstream.h"
#include "TFTstreamAdafruitGfx.h"
#include "TFTstreamBar.h"   // バーを使う場合だけ

static Adafruit_ILI9341 tft(TFT_CS, TFT_DC);
static tftstream::AdafruitGfxDriver<Adafruit_ILI9341> drv(tft);
static tftstream::Display<
    tftstream::AdafruitGfxDriver<Adafruit_ILI9341>, 4, 16>
    screen(drv);   // 差分フィールド4個、各16文字までキャッシュ

tft.begin();       // デバイス固有初期化は利用側
screen.begin(tftstream::color::Black);

// cursor: 断片ごとに即描画し、文字幅分だけ x が進む
screen.cursor(0, 0) << tftstream::fg(tftstream::color::White)
                    << "Temp " << 23 << "C";

// field: 差分描画。同じ値ならドライバを一切呼ばない
screen.field(0, 0, 16) << "T=" << tftstream::fixed(235, 1);
screen.field(1, 0, 24) << "H=" << tftstream::width(3) << 40;

tftstream::draw_bar(screen, 0, 40, 100, 10, 65,
                    tftstream::color::Green, tftstream::color::Gray);

if (!screen) { /* screen.last_error() で内訳 */ screen.clear(); }
```

- `Display<Driver, FieldCount=0, FieldChars=16>`。フィールドを
  使わない `Display<Driver>` はキャッシュ RAM 0。
- マニピュレータ: `fg(color)` / `bg(color)`（RGB565、
  `tftstream::color::*` に基本色）、`width(n)`（次の断片だけ
  右寄せ空白詰め）、`hex()` / `dec()`。
- 数値は `int` / `unsigned int` / `long` / `unsigned long`、
  文字列、`char`、`fixed(scaled, decimals)`（float なし固定
  小数。`fixed(235, 1)` = `"23.5"`、`fixed(-5, 2)` = `"-0.05"`）、
  `fval(float, decimals)`（float 表示、opt-in。呼ばなければ
  float フォーマットコードは乗らない）。
- フォーマットは固定長バッファ内で自前完結し、`snprintf` を
  使わない（AVR では float printf が既定で無効で、リンク
  サイズも大きいため）。

## ドライバ概念（アダプタの契約）

テンプレート静的インターフェース（仮想関数なし）。アダプタは
以下7つを実装するだけ:

```cpp
bool    begin();                       // 初期化成否
int16_t width() const;                 // 画面幅 px
int16_t height() const;                // 画面高さ px
void fill_rect(int16_t x, int16_t y, int16_t w, int16_t h,
               uint16_t color565);
void draw_text(int16_t x, int16_t y, const char *text,
               uint16_t fg565, uint16_t bg565);
int16_t text_width(const char *text);  // 現在フォントでの幅 px
int16_t line_height();                 // 1行の高さ px（消去用）
```

TFT_eSPI / LovyanGFX 用アダプタは未実装。どちらも
`fillRect` / `drawString` 系と文字幅照会を持つので、同じ概念への
写像を1枚追加する形を想定する（実 API は実機確認時に確認して
から書く。伝聞で断定しない）。

## 差分描画の意味論（正直に）

- `field(index, x, y) << ...` は戻り値の一時オブジェクトに
  文字列を組み立て、**式の終わり（デストラクタ）で確定**する。
  変数に保持して後から流し込む使い方は想定しない。
- 前回と同じ**文字列・位置・前景色・背景色**なら、ドライバを
  一切呼ばない（SPI 転送ゼロ）。どれか変われば再描画する。
- 変わった場合は、旧位置で旧/新テキストの広い方の幅 × 行高を
  **背景色の矩形で塗ってから**新テキストを描く（残像消去）。
  可変幅フォントでも矩形塗り前提なら消し残しは出ない。
- 限界: 背景が単色でない画面（画像・グラデーションの上）では
  消去矩形が目立つ。その場合は field を使わず、背景の再描画を
  利用側で管理すること。また行高はドライバ照会値なので、
  フォント変更後は `invalidate_all()` してから使うこと。
- 初回描画と `invalidate_field()` / `clear_screen()` 後は
  消去矩形なしで描く（背景が既に塗られている前提）。
- フィールド容量（`FieldChars`）を超える文字列は、黙って
  切らず fail（`Error::Overflow`）で、描画もキャッシュ更新も
  しない。cursor の文字列断片も 64 文字超は同様に fail。
- バー（`draw_bar`）は差分描画しない（毎回2矩形）。
  `percent` は 0..100 にクランプし、クランプ自体は fail に
  しない。値が変わったときだけ呼ぶのが前提。

## 状態とエラー

他 Stream と統一: good / fail、sticky、`clear()` は状態のみ
リセット（フィールドキャッシュ・画面は不変）。

| Error | 意味 |
| :--- | :--- |
| `NotInitialized` | `begin()` 前に描画した |
| `Driver` | ドライバ初期化失敗（`begin()` が false。状態は汚れず再試行可能） |
| `Overflow` | フォーマット/フィールド容量あふれ（描画していない） |
| `OutOfRange` | 画面外開始・フィールド番号範囲外・サイズ0以下の矩形 |

画面右端をはみ出すテキストは描く（ドライバ側クリップ前提）。
矩形（`fill_rect` / バー）は画面内へクリップする。

## やらないこと（将来検討）

- 画像デコード（JPEG/PNG 等）、タッチ入力、フォント生成・
  埋め込み、アニメーション基盤、ウィジェット/レイアウト
  エンジン、ダブルバッファ/スプライト管理。
- TFT_eSPI / LovyanGFX アダプタ（実機と実 API 確認が先）。
- スレッド / 割り込み安全性は保証しない（他 Stream と同じ）。

## 検証状況（層を分けて記録）

- ①ホスト: モックドライバ（描画呼び出し記録）で
  **106 checks 全通過**（cursor の文字列/整数/負数/固定小数/
  float/色/width/hex、x 前進、桁あふれ fail、画面外 fail、
  field 差分（同値で再描画なし・変化で消去矩形＋再描画・
  色/位置変更・invalidate・clear_screen）、フィールド容量
  境界、バー割合境界（0/50/100/範囲外クランプ/最低1px）、
  初期化失敗と再試行、未初期化描画 fail）。
  `g++ -std=c++11 -Wall -Wextra -Werror`、ASan+UBSan も全通過。
- ①ホスト（アダプタ構文）: Adafruit アダプタ＋利用コードを
  `tests/mock_adafruit/` のモックヘッダに対してコンパイル・
  実行し、構文と概念の整合だけ確認した（実ライブラリ確認では
  ない）。
- ②実コンパイル（Nano）: Arduino Nano（`arduino:avr:nano`、
  AVR コア 1.8.8）でコア＋モックドライバの
  [`examples/TftCoreMockNano/`](examples/TftCoreMockNano/) が成功。
  **Flash 4,128 B / 30,720 B、RAM 358 B / 2,048 B**
  （Serial 出力＋フィールド2個×16文字キャッシュ込み）。
  差分描画コアが AVR でも通ることの確認であり、実 TFT 描画の
  確認ではない。
- ②実コンパイル（実ドライバ）: **未実施**。Adafruit_GFX /
  Adafruit_ILI9341 実ライブラリでのコンパイルはしていない。
  `TftAdafruitBasic` は未検証の雛形として残す（CI のコンパイル対象にも入っていない）。
- ③実機: **未実施**。

### 実機確認の要点（実施時）

1. 手元の TFT（ILI9341 / ST7789 等）で `TftAdafruitBasic`
   （ピン設定済み）を動かし、タイトルとカウンタが表示される
   こと。同値フィールド（temp）がちらつかず、変化する
   フィールド（count）に残像が残らないこと。
2. 桁数が減る変化（例: 100 → 99）で旧表示が消えること。
   可変幅フォントに替えた場合も消し残しが無いこと
   （`text_width` / `line_height` の照会値が実フォントと
   合っているか）。
3. バーの割合表示と画面端クリップ、回転（setRotation）後の
   `width()` / `height()` 追随。
4. 制御ループ（サーボ等）と並行させ、差分描画で SPI 転送が
   実際に減っていること（同値更新で転送が走らないこと）。
5. TFT_eSPI / LovyanGFX アダプタを書く場合は、その時点で
   実 API（文字幅照会・背景付き描画の有無）を確認してから。

## ライセンス

[LICENSE](LICENSE)（Low Copyright Custom License v2.4）を参照。
日本語が優先言語です。

## 開発内部資料について

開発側リポジトリ専用で、公開側には含めません。
