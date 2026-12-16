# 上流の取り込み — 2026-12-16 (test ブランチ)

12-15 の再照合は各リポジトリの先頭だけを見て「取り込み済み」としていた箇所があり、また ruje0504-2/windows-switch が対象に入っていなかった。ファイル単位で照合し直し、次を入れた。

| 出典 | 内容 | 入れた先 |
|---|---|---|
| DanilKhmyrov/windows-switch `31aaf8a` | UEFI SD: 読み出し待ち 1 s、失敗時のリトライほか(パッチ 10 本 + ビルドスクリプト) | `drivers/t214-aula/upstream-src/{patches,uefi}/` |
| DanilKhmyrov/windows-switch `29ac2fc` | OLED GPU デスクトップのビルド修正、`gpudesk.ps1` のログ項目 | `drivers/t214-aula/upstream-src/{desktop,drivers/nvk}/` |
| ruje0504-2/windows-switch `29146ae` | Tsunami714a の `step.log` トレースをオプトインにする修正(`OLED_STEP_LOG_FIX=1`、既定では何もしない) | `drivers/t214-aula/upstream-src/{drivers/nvk,docs}/` |

## 確認したこと
- NintendoSwitchPkg `09c3ade4` に `patches/` を `container-build.sh` と同じ選び方で適用: AArch64 29 本、AArch64+WIN11 34 本、ARM32 22 本、すべて適用できた。
- AArch64 の DEBUG ビルド(既定 / WIN11=1)が edk2-stable202102 + GCC 13.3 で通り、`TEGRA210_EFI.fd` ができた(GCC 13 のため `-Werror` は外した。Docker は未使用)。
- `prepare_oled_trace.sh`: ピンした mesa f5327b6 では no-op、内容の違う `trace_compat.c` には触れずに終了コード 1。
- `tools/check_aula_audit.py`、`tools/aula_layout.py --check`、`tools/check_no_proprietary.py`。

## 未確認
- 実機。ARM32 のコンパイル。`build_desktop.sh` の Docker ビルド。
- `oled-step-log-opt-in.patch` の当たる `trace_compat.c` は、ruje0504-2/mesa-switch-woa のどちらのブランチにも無い(Tsunami714a の手元の tree 用)。実物への適用は試せていない。上流の測定値(D3D11CreateDevice 13374 ms → 227 ms)も W4T では再現していない。

## 取り込まなかったもの
- ruje0504-2/turbo-switch-vulkan: Horizon OS homebrew 用の静的 libvulkan.a(devkitA64/libnx)。Windows ドライバには当て先が無い。
- ruje の `sc7-test` / `codex/sc7-neon-fixes`: 12-10 の判断のまま。
