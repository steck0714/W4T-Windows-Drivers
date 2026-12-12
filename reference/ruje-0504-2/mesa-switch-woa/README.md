# ruje0504-2/mesa-switch-woa の `tegra-x1-wddm/` — 上流のままの参照コピー

上流: https://github.com/ruje0504-2/mesa-switch-woa  ブランチ `tgd3d-vulkan` のコミット `f5327b6fd6222b4ef9ddec3d9e4d5621a2185047`(取得 2026-12-12(前回 `1dbc9e57` から差分更新。12-04 の KMD 0.1.0.161 と tgd3d の統合ベースラインまでの 349 コミットを含む))。ライセンス: ファイルごとの SPDX(MIT が大半、GPL-2.0-only、BSD-2-Clause-Patent ほか)。**無改変**(下の除外分を除く)。
上流は Mesa のフォーク全体(約 400 MB)なので、**`tegra-x1-wddm/` だけ**(2249 ファイル)を置いた。Mesa 本体は置いていない。実行ファイル類は無いが、証跡の生データ `.bin` 2 個(`docs/windows-native-graphics/` の `sd0513-…entry-marker.bin`、`sd0515-…native-original.bin`)だけは W4T の方針(バイナリを置かない)に合わせて入れていない。パスと SHA-256 は `EXCLUDED-BINARIES.sha256`、上流から取得できる。

- `tools/ci/mesa-switch-woa.rev` は既に `f5327b6f` を指している(この参照コピーと同じコミット)。`external/mesa-switch-woa/` の 11 ファイルも、このコミットと完全に一致することを確認した。ABI の差は `ERISTA-GPU-INTEGRATION-ja.md` の「未同期」を参照。
- 全ファイルの SHA-256: `MANIFEST.sha256`(`tegra-x1-wddm/` のみ。この `README.md`、`EXCLUDED-BINARIES.sha256` と自身を除く)。
