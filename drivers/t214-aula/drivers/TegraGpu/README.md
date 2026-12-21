# TegraGpu(Switch 有機EL / HEG-001 / Aula)

`drivers/t214-hoag/TegraGpu`(元は ruje0504-2/mesa-switch-woa の `tegra-x1-wddm`)を元にした有機EL用のフォルダ。
**有機EL実機では未確認。** 実機の記録があるのは Lite だけで、その記録はこのGPUが有機ELで動く根拠にはならない。

- ビルド: `.github/workflows/build-aula-gpu.yml`
- ACPI: `ACPI\SWOA0F01`。OLEDの判定と輝度制御は `windows/resources.c` と `platform/aula_dsi.c`。
- ファン・GPU電源ブリッジ(`\Device\SwitchBacklight`)は `swbatt.sys` が担当する。Lite の SwitchFan は入れない。
- `integration/switch-lite/windows/SwitchFan/src/` に残るヘッダは、ドライバとブリッジ間の ABI としてテストが参照する。
- コメント内の "Lite" "SwitchFan" は、元コードで Lite の実機により確かめた値やブリッジ相手の説明。
- ファームウェアは含まない(導入後に fwfetch `--profile aula` で配置)。

## Lite から引き継いだもの(有機EL用)
- `integration/switch-oled/performance-check/`: GPU性能と輝度の確認ツール(mingw ヘッダと clang で別途ビルド。CI対象外)。
  `switchfan` の設定が無ければその表示は出ない。
- `tools/tgd3d-default/` と関連スクリプト: D3D11 スタックの導入・復元用。有機ELでは未確認。
- 入れていないもの: `tgd3d-trial` / `dvfs-integration` / `nvdec-resource-trial`(SwitchFan と `SWOA0402` が前提)。
