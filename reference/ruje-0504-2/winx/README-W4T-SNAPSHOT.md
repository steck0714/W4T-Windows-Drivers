# ruje0504-2/winx — 上流のままの参照コピー(ビルド済みバイナリを除く)

上流: https://github.com/ruje0504-2/winx  ブランチ `hdh001-hekate-sd` のコミット `5fd4994bf6f3f8d3d30719c6c49ed846a46d6770`(取得 2026-12-12(前回 `36197a3` から差分更新。11-30 の Iowa/Aula/Icosa/Hoag 4 基板のソース準備 156 コミットを含む))。ライセンス: **GPL-2.0-only**(`LICENSE`、`NOTICE.winx.md`。EDK2 由来は BSD-2-Clause-Patent、ファイルの先頭に従う)。**無改変**。
W4T の方針(ビルド済みは `build/` だけ)に合わせて、**`.bin` / `.efi` / `.fsdrv` / `.img` と `winx-display/SampleDisplay.sys`・`sampledisplay.cat` は入れていない**(54 ファイル)。パスと SHA-256 は `EXCLUDED-BINARIES.sha256`。上流から取得できる。サブモジュール `WindowsDrivers/t214/Hoag-companion`(`.gitmodules`)の中身は含まれない。
`bl33.bin` を配るときの対応ソースの扱いは `NOTICE.winx.md` の 4 を参照。

- 上流の `README.md` などはそのまま。この説明は `README-W4T-SNAPSHOT.md`。
- 全ファイルの SHA-256: `MANIFEST.sha256`(この説明と `EXCLUDED-BINARIES.sha256`、自身を除く)。
