# ruje0504-2/mesa-switch-woa の `tegra-x1-wddm/` — 上流のままの参照コピー

上流: https://github.com/ruje0504-2/mesa-switch-woa  ブランチ `tgd3d-vulkan` のコミット `6ce029364e04eefb5ca47e0605229b841d9a1888`(取得 2026-12-21(前回 `f5327b6f` から差分更新。KMD の通常割り当て上限・DVFS・runtime 間接パケットなど 6 コミット、`tegra-x1-wddm/` は 47 ファイル。ハード未使用の候補)。12-12 は `1dbc9e57` → `f5327b6f`(349 コミット))。ライセンス: ファイルごとの SPDX(MIT が大半、GPL-2.0-only、BSD-2-Clause-Patent ほか)。**無改変**(下の除外分を除く)。
上流は Mesa のフォーク全体(約 400 MB)なので、**`tegra-x1-wddm/` だけ**(2268 ファイル)を置いた。Mesa 本体は置いていない。実行ファイル類は無いが、証跡の生データ `.bin` 2 個(`docs/windows-native-graphics/` の `sd0513-…entry-marker.bin`、`sd0515-…native-original.bin`)だけは W4T の方針(バイナリを置かない)に合わせて入れていない。パスと SHA-256 は `EXCLUDED-BINARIES.sha256`、上流から取得できる。

- `tools/ci/mesa-switch-woa.rev` は `6ce02936` を指す(この参照コピーと同じコミット)。`external/mesa-switch-woa/` の 11 ファイルは `f5327b6f` と `6ce02936` で同一で、どちらとも完全に一致する。ABI の差は `ERISTA-GPU-INTEGRATION-ja.md` の「未同期」を参照。
- 全ファイルの SHA-256: `MANIFEST.sha256`(`tegra-x1-wddm/` のみ。この `README.md`、`EXCLUDED-BINARIES.sha256` と自身を除く)。
