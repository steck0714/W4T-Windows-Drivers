# 2026-12-21: Switch Lite の実機用 bl33.bin を作る

Lite のファームは SD カードごとの情報を埋め込みます。別のカード用の bl33.bin は Windows のパーティションを認識しません。

## カードに必要な構成 (ruje0504-2 の R3 レイアウト)
- ハイブリッド MBR + GPT (エントリ 11 個)
- GPT の 11 番: 名前 `WINARM`、ちょうど 80 GiB の NTFS。MBR の 4 番も同じ範囲
- MBR の 1 番は FAT32、3 番までに 0xEE の保護エントリ

## 手順
1. PC (管理者) で: `py -3 tools/lite_card_header.py \\.\PhysicalDriveN hdr`  (カードは読むだけ)
2. `bash build.sh --lite --lite-target=hdr/winarm-target.h`
3. `out/bl33.bin` と、対応する bl31.bin を SD の `switchroot/woa-lite-winwr/` へ
4. SD ドライバ (Tegra210Sdhc) も **同じ winarm-target.h** でビルド・署名する。組み合わせが違うと 0x7B になる
   (詳細: ruje0504-2/winx の docs/hdh001-winarm-r3/README.md)

## 確認したこと
模擬カードイメージで 1 と 2 が完走し、1,048,576 B の bl33.bin ができた。
実カード、Windows 上でのツール実行、実機起動は未確認。
