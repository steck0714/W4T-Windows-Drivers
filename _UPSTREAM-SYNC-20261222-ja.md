# 上流同期 2026-12-22

## 取り込み
- hayato41200/Windows-for-Switch-Drivers `93709a6` → `0b52aa8`(2026.12.21.1)を `drivers/t210-icosa/` へ3方向マージ。
  - 追加: `drivers/SwitchJoy/`、`kits/Switch-Joy/`、SwitchCenter のクイックメニュー等。
  - `README.md` / `README-ja.md` は独自版と衝突するため未適用。
- `switchjoy` は `tools/ci/drivers-t210.json` に任意(optional)ドライバとして登録(専用 `build.ps1` を使用)。
  - **このリポジトリの ACPI では UART-B(`ACPI\NVDA0100`)が既定で無効**(SError 回避)。有効化は `-D SWITCH_ACPI_UART2=1`。
    Erista で未確認のため、既定値は変えていない。ドライバを先に入れず UART を公開すると、Windows 標準ドライバが掴む可能性がある。

## 有機EL(Aula)の GPU
- `drivers/t214-aula/TegraGpu/` を新設(`drivers/t214-hoag/TegraGpu` の複製)。`build-aula-gpu.yml` はここをビルドする。
  実機未確認。Aula 専用の設計変更はまだ無い。

## Erista 内の Aula コード
- `platform/aula_dsi.*` と有機EL輝度は ruje 版の共通ツリー由来。SoC/ボードIDで実行時に判定し、Erista では有効にならない。削除していない。

## 未対応
- ruje0504-2/mesa-switch-woa の `tegra-x1-wddm`(`6ce0293`)と W4T の GPU ドライバの差分は未移植
  (`2ba0c60` 基準の機械マージで衝突18ファイル。Windows ビルドで確認できないため)。
- hayato41200/Windows-for-Switch R449H(TVアダプタ接続時に UEFI の USB を起動しない)は winx 側へ未反映。

## 確認(Linux ホストのみ)
- `tools/ci` テスト31件、Erista GPU ホストテスト、GM20B-Diagnostic 44件、資格表記・ABI・HWID などの検査: 成功。
- `check_dsdt_compile.py` は iasl が無いためスキップ。Windows/WDK ビルドと実機は未確認。
