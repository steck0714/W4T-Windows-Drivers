# ACPI: t214/aula/ruje (HEG-001, Mariko / Aula (OLED))

- 元: ruje0504-2/winx `5fd4994bf6f3f8d3d30719c6c49ed846a46d6770`(hdh001-hekate-sd)
- 生成: `tools/gen_model_acpi.py`。`Dsdt.asl` はこの型番のマクロで展開済み。
- 表のソース(`*.aslc`, `Platform.h`)は上流のまま(EDK2 でビルドするもの)。
- `\_SB.UAR2` は `SWOA0A01` に変更。
- **実機未確認**。ファームウェアのビルドには使っていない(参照用)。
- マクロ: `SWITCH_ACPI_SD_NVTSDHC`, `SWITCH_ACPI_XHCI_ENABLE`, `SWITCH_BOARD_MARIKO`, `SWITCH_B01_USB`, `SWITCH_B01_AUDIO`, `SWITCH_BOARD_OLED`, `SWITCH_BOARD_AULA`, `SWITCH_OLED_GPU`, `SWITCH_DOCK_DISPLAY`, `SWITCH_JOYCON`
- ハードウェアID: NVD0D40, NVDA0101, NVDA0213, PNP0D10, PNP0D40, SWOA0101, SWOA0201, SWOA0316, SWOA0404, SWOA0910, SWOA0A01, SWOA0C04, SWOA0D03, SWOA0F01
