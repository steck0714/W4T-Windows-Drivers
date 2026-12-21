# ACPI: t210/icosa (HAC-001, Erista / Icosa)

- 元: ruje0504-2/winx `5fd4994bf6f3f8d3d30719c6c49ed846a46d6770`(hdh001-hekate-sd)
- 生成: `tools/gen_model_acpi.py`。`Dsdt.asl` はこの型番のマクロで展開済み。
- 表のソース(`*.aslc`, `Platform.h`)は上流のまま(EDK2 でビルドするもの)。
- `\_SB.UAR2` は `SWOA0A01` に変更。
- GPU ノードは W4T の `acpi/t210/icosa/gpu0.asl.inc`(`SWOA0F02`)に置き換え。
- **実機未確認**。ファームウェアのビルドには使っていない(参照用)。
- マクロ: `SWITCH_ACPI_SD_NVTSDHC`, `SWITCH_ACPI_XHCI_ENABLE`, `SWITCH_BOARD_ERISTA`, `SWITCH_BOARD_ICOSA`, `SWITCH_ERISTA_GPU`, `SWITCH_ACPI_SWOA_ENABLE`, `SWITCH_JOYCON`
- ハードウェアID: NVD0D40, NVDA0101, NVDA0213, PNP0D10, PNP0D40, SWOA0101, SWOA0201, SWOA0301, SWOA0401, SWOA0501, SWOA0601, SWOA0701, SWOA0801, SWOA0901, SWOA0910, SWOA0A01, SWOA0B01, SWOA0C01, SWOA0F02
