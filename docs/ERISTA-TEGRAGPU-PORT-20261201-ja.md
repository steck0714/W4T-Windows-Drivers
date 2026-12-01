# TegraGpu t214-hoag → t210-icosa(Erista)移植 第2段(2026-12-01)

ベース: drivers/t214-hoag/TegraGpu(ruje0504-2/mesa-switch-woa 2ba0c60 の表示統合版)。第1段(Tegra210I2c、270cc51)の続き。

## 取り込んだもの
- core/ 全体、GM20B 共通プラットフォーム(frontend/GR/MMU/ACR/PMU/interrupt)、DC(縦画面 scanout)、NVDEC プラットフォーム、tgd3d 変換部、host テスト。
- Windows 層(windows/)一式(panel/VidPN/scanout、NVDEC adapter、submit/paging 等)。
- ABI ヘッダを上流 2ba0c60 に更新(adapter/allocation/submit/nvdec/nvdec_escape/kmt)。tools/check_abi_sync.py のピンも更新。

## Erista 固有として残した/作ったもの
- 電源: MAX77621(GPU 0x1C)+ MAX77620 GPIO6(0x3C)。I2C5 は ACPI の SPB 接続 2 本。windows/platform_io.c は旧 Erista 版(SPB 直結)。
  t214 の共有レール/ブリッジ API(TgGpuPlatformAbandonRail 等)は何もしないシム。
- クロック: 従来の GPCPLL(固定 460.8 MHz、/DTG_GPU_RENDER_KHZ=768000 で 768 MHz)。chipset 0x12b、ACPI ID SWOA0F02。
- DVFS/EMC 投票: 無し(windows/dvfs.c は不活性スタブ)。SwitchFan 連携も無し。
- NVDEC クロック(hekate bdk/soc/clock.c・hw_init.c を確認):
  - CAR 配置(NVDEC ソース 0x698、有効化 CLK_ENB_Y bit2、RST_DEV_Y 0x2A8)は既存コードと一致。
  - クロックの持ち主が居ないため windows/host1x_clock.c は「継承」方式。vdd_core を MAX77620 SD0(600mV+reg×12.5mV)から読み、
    PLLP_BASE(0x600060A0)と Host1x ソース(0x60006180)は読み取り専用リソースで読む。NVDEC リソースは 13 本(PllpBase 追加)。
  - Erista の vdd_core は hekate が 1.125V に設定するため、NVDEC クロック判定の上限を 1.05V→1.125V に拡張(テスト更新済み)。
- 表示: POST フレームバッファ 0xF5A00000(720x1280、hekate memory_map.h。Erista/Mariko 共通)。

## 検証状況
- 通過: build.py --host-only(gcc、mesa-switch-woa 2ba0c60): core、電源、クロック、frontend/GR/MMU/ACR/PMU、interrupt、NVDEC platform、DC、tgd3d 変換。
- 通過: tools/check_credits.py、check_abi_sync.py、check_acpi_resources.py。
- 未確認: windows/ は未コンパイル(WDK/clang-cl が無い環境)。CI(build-erista-gpu)で初めてコンパイルされる。
- 未確認: 実機(表示、NVDEC、GPU 描画)。ACPI の Display A / 3 本目の割込み / PllpBase ビューは tools/build_display_acpi.py・build_nvdec_acpi.py で DSDT に入れる必要がある。
- 未実装: Erista の DC/パネル初期化(l4t・hekate di.c 相当)は POST のまま引き継ぐ前提。独自初期化は書いていない。

## 外したもの
integration/switch-lite、tools/dvfs-integration、nvdec-resource-trial、tgd3d-default、tgd3d-trial、defer_provider.c(Lite 専用)。
tests/test_platform_windows.c(旧 Erista 版)と、t214 の共有レール/DVFS/host1x ブリッジ用の Windows テスト 3 本。

## 入力の変更
build.py --mesa は mesa-switch-woa 2ba0c60 が必要(plain mesa-switch 0ff52079 では nvk_mme_slots.h が無く通らない)。ワークフローも同じに変更。
