# Changelog

## 0.1.0 (2026-12-27) — 初期開発版

- Stream シリーズ統括リポジトリのプロトタイプから切り出した
  初期開発版。コア（cursor 即時描画、field 差分描画、固定長
  フォーマット、マニピュレータ、状態語彙）、水平バー
  （opt-in）、Adafruit_GFX アダプタ（opt-in、ホストモック確認
  まで）を含む。
- バージョン文字列を `0.1.0` に統一（`TFTSTREAM_VERSION`、
  `library.properties`、README 日英）。
- 実機未検証。実ドライバ（Adafruit_GFX 実ライブラリ）での
  コンパイルも未実施。TFT_eSPI / LovyanGFX アダプタは未実装。
- 検証: ホスト 106 checks＋ASan/UBSan 全通過、Nano
  （モックドライバ）実コンパイル Flash 4,128 B / RAM 358 B。
