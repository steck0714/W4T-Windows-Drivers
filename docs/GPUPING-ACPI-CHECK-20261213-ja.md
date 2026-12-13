# winx-test: Erista GPU の ACPI / bl33 確認(2026-12-13、基準 8bde73d)
コード変更はありません(確認結果のみ)。
- `./build.sh --erista-gpu` で `ACPI\SWOA0F02`(GPU0)とGPUハンドオフが入る。付けないと入らない
- snapshot の DSDT に `tools/erista-gpu/apply_gpu_patch.py` を当て、`SWITCH_ERISTA_GPU`(IRQあり/なし)で iasl コンパイル成功(0 Errors)
- GpuPing 0.7 の実機結果(電源投入OK、BOOT_0=0x12B000A1、GPCCSはリング起動後に動作)と、GPU0 の資源(BAR0 0x57000000、CAR 0x60006280、PLLP_OUT5、PMC clamp、MC flush、I2C 0x1C/0x3C)・ハンドオフ(リセット+クランプで渡す)に矛盾なし
- IRQ(`SWITCH_ERISTA_GPU_IRQ`)は未試験のため off のまま
- GPUドライバ側の修正は `test` ブランチ用zipを参照(PRIリング起動)
未確認: EDK2フルビルド、実機でのWindows起動後のGPU動作
