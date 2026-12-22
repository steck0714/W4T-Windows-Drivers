# 上流同期 2026-12-22

## 取り込み
- hayato41200/Windows-for-Switch-Drivers `93709a6` → `0b52aa8`(2026.12.21.1)を `drivers/t210-icosa/` へ3方向マージ。
  - 追加: `drivers/SwitchJoy/`、`kits/Switch-Joy/`、SwitchCenter のクイックメニュー等。
  - `README.md` / `README-ja.md` は独自版と衝突するため未適用。
- `switchjoy` は `tools/ci/drivers-t210.json` に任意(optional)ドライバとして登録(専用 `build.ps1` を使用)。
  - ACPI: UART-B の ID を `NVDA0100` から `SWOA0A01` に変えて公開した(Windows 標準ドライバが未クロックの UART に触れないようにするため)。
    参照 DSDT(`acpi/`)と、winx-test の `tools/acpi_uart2.py`(ファームウェアのビルド時に適用)の両方。
    `switchjoy.inf` は両方の ID に対応。上流(hayato41200)は `NVDA0100` のままで、上流側では実機確認済みと思われるが、
    この ID 変更と W4T の組み合わせは実機未確認。

## 有機EL(Aula)の GPU
- `drivers/t214-aula/drivers/TegraGpu/` を新設(`drivers/t214-hoag/TegraGpu` が元。Lite専用のSwitchFan本体・INF、試験用スクリプト、性能チェックは除いた)。`build-aula-gpu.yml` はここをビルドする。
  実機未確認。Aula 専用の設計変更はまだ無い。

## Erista 内の Aula コード
- Erista 専用化のため `platform/aula_dsi.*` と有機EL輝度は削除した。明るさは SwitchFan(`\Device\SwitchBacklight`)経由。テストは `tests/test_brightness.c`(ホスト)。

## 未対応
- ruje0504-2/mesa-switch-woa の `tegra-x1-wddm`(`6ce0293`)と W4T の GPU ドライバの差分は未移植
  (`2ba0c60` 基準の機械マージで衝突18ファイル。Windows ビルドで確認できないため)。
- hayato41200/Windows-for-Switch R449H(TVアダプタ接続時に UEFI の USB を起動しない)は winx 側へ未反映。

## 確認(Linux ホストのみ)
- `tools/ci` テスト31件、Erista GPU ホストテスト、GM20B-Diagnostic 44件、資格表記・ABI・HWID などの検査: 成功。
- `check_dsdt_compile.py` は iasl が無いためスキップ。Windows/WDK ビルドと実機は未確認。

## ACPI(SoC・コードネーム別)
- `acpi/t210/icosa`、`acpi/t214/{iowa,hoag,aula}` に分けた(旧 `acpi/HAC-001` などの型番別フォルダと `acpi/t210/` 直下のファイルを移動)。iasl でのコンパイルのみ確認。
- 有機EL の動作報告がある DanilKhmyrov 版の DSDT は、パッチを適用した完全なソースとして `acpi/t214/aula/Dsdt.asl` に置いた(詳細は同じフォルダの `README.md`)。ruje 版は `acpi/t214/aula/ruje/`。
- 注意: winx-test の `--erista-gpu` は ruje 土台(`--joycon` / `--erista-dock`)だと `apply_gpu_patch.py` が「適用済み」と判断して
  飛ばすため、GPU ノードが `SWOA0F01` のままになる可能性がある(W4T の Erista TegraGpu は `SWOA0F02`)。未修正。
