# クレジット

このリポジトリ(全ブランチ)は、多くの先行プロジェクトと作者の成果の上にある。**ここに載っている全員の著作権と許諾条件を尊重すること。**
`main` にはコードを置かない。このファイルは `test` / `winx` / `winx-test` ブランチのクレジットと NOTICE をまとめたもので、本文中のパスはそれらのブランチのもの(2026-12-22 時点)。
抜けや誤りに気づいたら Issue / PR で直してほしい。

## 主な作者・プロジェクト
| 作者・プロジェクト | 主な貢献 |
|---|---|
| steck0714 | このリポジトリと winx の管理、統合 |
| hayato41200 | Windows-for-Switch(UEFI / ACPI)と Windows-for-Switch-Drivers |
| ruje0504-2 | Windows-for-Switch-Drivers(T214)、winx、mesa-switch-woa、windows-switch の追加修正 |
| DanilKhmyrov | windows-switch(有機EL の UEFI・shim・ドライバ)。有機EL の ACPI とローダーの出典 |
| imbushuo / Bingxing (Ben) Wang | NintendoSwitchPkg(UEFI の土台)、Coreboot |
| TianoCore / Intel、ARM、Linaro、Andrei Warkentin | EDK II とそこから引き継いだコード |
| CTCaer、naehrwert、shchmue、Billy Laws | hekate、Switchroot のカーネル・DT・ATF |
| Switchroot / LineageOS for Switch | L4T / Android の Switch 対応、BL31、ファームウェア取得の仕組み |
| NVIDIA | nvgpu、nvidia-dc、L4T、レジスタ定義 |
| Linux カーネル / nouveau / brcmfmac の開発者(Red Hat、Broadcom ほか) | GPU・Wi-Fi の参照と移植元 |
| Mesa / NVK、danfromtico | GPU ユーザーモード、コマンドエンコーダ |
| fincs(deko3d)ほか devkitPro | GPU 関連(各ファイルの表示に従う) |
| brunostjohn | ios-on-switch-lmao(ハードウェア操作の参照) |
| Microsoft | サンプル(PEP、グラフィックス)、WDK の資料 |
| pbatard | EfiFs、ntfs-3g UEFI ドライバ |
| dongrez1990-cloud | `core_voltage.h` の照合先 |
| Claude(Anthropic) | steck0714 の依頼による実装・修正・文書(`Co-Authored-By` で記録) |

## ライセンス本文
GPL-2.0 の全文はこのブランチの `LICENSE`。MIT / ISC / BSD / MS-PL などはファイルごとの表示と、`test` ブランチの `COPYING.md`・`LICENSES/`・各 `NOTICE` に従う。

## AI アシスタント
| 名前 | 内容 |
|---|---|
| Claude（Anthropic） | steck0714 の依頼で、CI 失敗の修正、`winx-test` ブランチの patch（`patches/0005`〜`0016`）、`build.sh` の修正と `--fast-init` / `--sd-fast`、`tools/l4t/`、`docs/l4t-from-winx-ja.md` などを作成。コミットは `Co-Authored-By` で記録。実機では未確認の変更を含む。掲載は steck0714 の許可による |

## ソース由来（コードまたは仕様の出典）
| 出典 | 作者・権利者 | 使った部分 | ライセンス |
|---|---|---|---|
| [winx / NintendoSwitchPkg fork](https://github.com/steck0714/winx) の `NOTICE.winx.md`（winx 側のファイル。本リポジトリには未同梱） | steck0714 ほか。ドライバ群の原作は hayato41200、ruje0504-2、steck0714、CTCaer など（`drivers/*/LICENSE`・`NOTICE.winx.md` に従う） | `drivers/t210-icosa`・`drivers/t214-hoag` の全ドライバ、ACPI(DSDT)、kit、app | 各ディレクトリの `LICENSE` |
| [hayato41200/Windows-for-Switch(-Drivers)](https://github.com/hayato41200) | hayato41200 | Wi-Fi(BCM4356)・Bluetooth・Audio・Battery 等のベース | 同梱 `LICENSE` |
| [ruje0504-2/Windows-for-Switch-Drivers](https://github.com/ruje0504-2/Windows-for-Switch-Drivers) / [mesa-switch-woa](https://github.com/ruje0504-2/mesa-switch-woa) | ruje0504-2 | T214 Wi-Fi 共通コア、TegraXusb、TegraGpu(KMD)、Windows 向け NVK backend、KMT ABI | ファイルごとの SPDX 表記に従う（Mesa 由来は MIT、T214 電源実装と KMDF probe は GPL-2.0-only。`drivers/*/TegraGpu/NOTICE`） |
| [danfromtico/mesa-switch](https://github.com/danfromtico/mesa-switch)（`0ff52079`）、[Mesa / NVK](https://docs.mesa3d.org/drivers/nvk.html) | danfromtico、Mesa・NVK 開発者 | GPU コマンドエンコーダ、シェーダ(NAK)・NVK の GM20B 対応。ホストテストの検証元 | MIT |
| [DanilKhmyrov/windows-switch](https://github.com/DanilKhmyrov/windows-switch) | DanilKhmyrov | 電源ボタン長押し→Ctrl+Alt+Del（swhid）の挙動、swbatt、touchread、tune.ps1（`reference/windows-switch/`） | GPL-2.0（同梱 `LICENSE`） |
| SwitchDrivers（2026.11.x 各版）、`windows-10-switch-arm64-*` | 各配布者 | 段階0スクリプト、manifest、ドライバ構成の突き合わせ（`reference/switchdrivers-*`） | 各配布物に従う |
| [CTCaer/hekate](https://github.com/CTCaer/hekate) | CTCaer、naehrwert、shchmue、Billy Laws ほか | MAX77620/MAX77621/BM92T36/BQ24193/MAX17050 のレジスタ・シーケンス、I2C、Joy-Con、タッチ、ALS、GPU 電源順（`reference/l4t/hekate/`） | GPL-2.0 |
| [CTCaer/switch-l4t-kernel-nvgpu](https://github.com/CTCaer/switch-l4t-kernel-nvgpu)（Switchroot の nvgpu） | NVIDIA CORPORATION、CTCaer、Switchroot | GM20B の GPCPLL(`clk_gm20b.c`)・レジスタ定義（`reference/l4t/nvgpu/`）。Erista GPU の PLL ロック手順の修正根拠 | MIT |
| [CTCaer/switch-l4t-platform-t210-nx](https://github.com/CTCaer/switch-l4t-platform-t210-nx) | Billy Laws、CTCaer | PMIC・電源ツリー、GPU レール(MAX77621 0x1C、618.75〜1150mV、初期 1000mV)、DVFS 上限（`reference/l4t/platform-t210-nx/`） | GPL-2.0 |
| [Switchroot](https://switchroot.org) / L4T / LineageOS for Switch | Switchroot チーム、NVIDIA | Linux/Android 側の Switch ハードウェア対応という全体の背景、ブート連鎖 | 各プロジェクトに従う |
| EDK II / NintendoSwitchPkg | TianoCore、各ポート作者 | UEFI 側（本リポジトリには含めない。ACPI の前提） | BSD-2-Clause-Patent ほか |
| Linux nouveau v6.12（`nvkm/subdev/mmu/vmmgf100.c` ほか）| Red Hat Inc. 2017、nouveau 開発者、NVIDIA | GM20B のページテーブル形式（`core/gm20b_mmu.c`）、PMU 手順の参照。許諾文は `drivers/*/TegraGpu/NOTICE` に全文 | MIT |

## Erista GPU（TegraGpu / SWOA0F02）で具体的に参照したファイルと値
どの値がどの上流のどこに対応するか。いずれも `reference/l4t/` に同梱（固定コミットは `reference/l4t/SOURCES.md`）。

| 使った値・手順 | 参照ファイル | 上流・固定コミット | 権利者 / ライセンス |
|---|---|---|---|
| GPU レール = MAX77621（I2C5 0x1C）、EN ピン = MAX77620 GPIO6、電圧 = 606.25mV + 6.25mV × code、VOUT/VOUT_DVS の書き順、CONTROL1=0xB0 / CONTROL2=0xC1（HOS 既定）、GPIO6 を push-pull・出力・High（0x09）にする設定、AME_GPIO bit6 | `hekate/bdk/power/max7762x.[ch]`、`max77620.h` | CTCaer/hekate `8e1392df4569ac501a115867056b13c361429e9e` | CTCaer、naehrwert、shchmue、Billy Laws ほか / GPL-2.0 |
| HIDREV 判定（chip 0x21、major 1 = T210、major 2 = T210B01 を拒否） | `hekate/bdk/soc/pmc.h`、`bdk/power/max7762x.h` | 同上 | 同上 |
| GPU レールの仕様の裏取り（0x1C、EN = max77620 の GPIO 6、最小 618.75mV、最大 1150mV、初期 1000mV、enable ramp 500µs、active-discharge / falling-slew / remote-sense） | `platform-t210-nx/kernel-dts/nx-platforms/tegra210-odin-pmic.dtsi`（`gpu_max77621_reg`） | CTCaer/switch-l4t-platform-t210-nx `cf785c4c176499b301170d79fe57b77f365b73cd` | Billy Laws、CTCaer / GPL-2.0 |
| GPCPLL（B1 = Erista の旧方式）: VCO 1300〜2600MHz、M 1〜255、N 8〜255、PL 1〜31（除数 = PL）、gpc2clk = 38.4MHz × N / PL、GPCCLK はその 1/2、ロック待ち 500+1、ロック検出 bit4 の扱い、bypass → IDDQ 解除 → COEFF → 有効化 → ロック → SYNC → SEL_VCO の順、出力分周・SVOP・slowdown の初期化、クロックカウンタ（800 参照クロック計数）、BOOT_GPU_UV_B1 = 1.0V | `nvgpu/gm20b/clk_gm20b.[ch]`、`nvgpu/hw-gm20b/hw_trim_gm20b.h` | CTCaer/switch-l4t-kernel-nvgpu `1ae0167d360287ca78f5a2572f0de42594140312` | NVIDIA CORPORATION、CTCaer、Switchroot / MIT |
| GPU 電源の投入順（レール → クロック → リセット → クランプ解除 → リセット解除） | `nvgpu/os-linux/platform_gk20a_tegra.[ch]` | 同上 | NVIDIA CORPORATION / GPL-2.0 |
| GPU 電圧 = 速度ビン（speedo）と周波数から決める式 `((c2·s/100 + c1)·s/100 + c0)`、Erista(GM20B) の CVB 係数（460.8MHz = {2122872, -95095, 1632}、768MHz = {2458841, -102685, 1632}）、電圧の下限 950mV（`speedo_to_vmin`）、µV を mV に切り上げる丸め | `linux-mainline/nouveau-volt/gm20b.c`、`gk20a.c` | torvalds/linux `666539eecdf4db623f5e3c3e55cf9f2dfad24aa4` | NVIDIA CORPORATION / MIT |
| GPU speedo の fuse 位置（`FUSE_CPU_SPEEDO_2`、シャドウ 0x7000F930）と、リビジョン別の換算式 | `linux-mainline/tegra-fuse/speedo-tegra210.c` | 同上 | NVIDIA CORPORATION / GPL-2.0-only |
| GM20B と GM20B_B が同じ HAL であること（Lite 由来の共通コアをそのまま使える根拠）、GR / FIFO / MMU / PMU / ACR の手順 | `nvgpu/gm20b/hal_gm20b.c`、`gr_gm20b.c`、`fifo_gm20b.c`、`mm_gm20b.c`、`pmu_gm20b.c`、`acr_gm20b.c` | 同上 | 同上 |
| GPU コマンドエンコーダ（ホストテストの検証元） | `src/nouveau/horizon/`（本リポジトリには含めず、CI で取得） | danfromtico/mesa-switch `0ff52079ca9e9e837ed27eb95a8d239f439a1864` | danfromtico、Mesa・NVK 開発者 / MIT |
| Lite 版 TegraGpu の構造（電源・クロック・計数・巻き戻しのロジック、Windows 側シェル、ACPI リソース構成） | `drivers/t214-hoag/TegraGpu/` | ruje0504-2/Windows-for-Switch-Drivers、ruje0504-2/mesa-switch-woa | ruje0504-2 / ファイルごとの SPDX（電源実装と KMDF probe は GPL-2.0-only） |
| Lite 版 SwitchFan（ファン・CPU・メモリ(EMC)制御、GPU の PMIC ブリッジ。Fan33 = `DriverVersion` 33） | `drivers/t214-hoag/SwitchFan/`（`drivers/SwitchFan` のコミット `c5ae935`） | ruje0504-2/Windows-for-Switch-Drivers `c5ae935b59c6229db4be23c561d31088503f40e4`。GPU ブリッジの実体 `t214/gpu_pmic.h`・`t214/emc_gpu_vote.h`・`t214/host1x_clock.h` は ruje0504-2/mesa-switch-woa `c77f8a61fd4b627b218fee1db34b654b4e7233a2` の `tegra-x1-wddm/integration/switch-lite/windows/SwitchFan/`（本リポジトリには含めず、CI で取得） | ruje0504-2 ほか / ファイルごとの SPDX（無いファイルは `drivers/t214-hoag/LICENSE` の GPL-2.0。`switchfan.c` は先頭に W4T-CREDIT ブロック） |

**電圧**: 速度別（CVB）の表を上記の出典から取り入れ、チップごとの speedo で計算する（固定値は廃止）。下限 950mV は nouveau の `speedo_to_vmin` の最大値、上限 1150mV は dtsi の `regulator-max-microvolt`。speedo の換算（fuse リビジョン別）は不確定なため、3 通りのうち最小値を使う安全側の扱い。

**コードの扱い**: 上記の値・手順は参照して、本リポジトリの実装として書き直したもの。NVIDIA の GPU ファームウェア（`NETB_img.bin` など 9 ファイル）は含めない。

## 公式資料（仕様の根拠。コードは含まない）
- Microsoft Learn: [KMDF](https://learn.microsoft.com/en-us/windows-hardware/drivers/wdf/)、[SpbCx](https://learn.microsoft.com/en-us/windows-hardware/drivers/spb/)、[GpioClx](https://learn.microsoft.com/en-us/windows-hardware/drivers/gpio/)、[VHF](https://learn.microsoft.com/en-us/windows-hardware/drivers/hid/virtual-hid-framework--vhf-)、[WiFiCx](https://learn.microsoft.com/en-us/windows-hardware/drivers/netcx/writing-a-wificx-client-driver)、[WDDM](https://learn.microsoft.com/en-us/windows-hardware/drivers/display/windows-vista-and-later-display-driver-model-architecture)、[Modern Standby のプラットフォーム設計](https://learn.microsoft.com/en-us/windows-hardware/design/device-experiences/platform-design-for-modern-standby)、[PEP](https://learn.microsoft.com/en-us/windows-hardware/drivers/kernel/platform-extension-plug-ins--peps-)
- NVIDIA / Maxim / TI / Broadcom の公開データシート・公開ソース（各ドライバの README に個別記載）

## ソース先頭のクレジット表示(2026-11-18 追加)
- `drivers/t210-icosa`・`drivers/t214-hoag` の `src` 等にある `.c/.cpp/.h` のうち、SPDX・Copyright の表示が無かった 39 ファイルに、先頭へクレジットブロック(`W4T-CREDIT-BEGIN`〜`END`)を足した。
  Erista 版は hayato41200/Windows-for-Switch-Drivers 由来(ruje0504-2 の古いコミットと一致、`docs/HAYATO-DRIVER-AUDIT-ja.md`)、Lite 版は ruje0504-2 の系統で共有実装は hayato41200 由来(`drivers/t214-hoag/README.md`)。
  **上流のファイルに個人の作者・著作権の行は無いので、ファイル単位の作者は書いていない**(分かっていないものを作らない)。もともと SPDX・Copyright があるファイル(Mesa/NVIDIA/ruje0504-2 等)には触れていない。
- `drivers/t214-aula` の `.c` 4 本は、上の表の DanilKhmyrov/windows-switch を出典・所有者として明記(`layout.json` で上流とのバイト一致を検証)。
- ファイル単位の作者が分かる人は PR でブロックを直してほしい。

## 本リポジトリでの追加作業
- 2026-11-18: OLED(Aula)枠の `swhid` / `swbatt` / `touchread` / `swagentsvc` と INF 3 本を、t210-icosa / t214-hoag と同じ「ドライバごとのフォルダ」(`drivers/t214-aula/drivers/`)へ移動。`.c` の先頭に出典・作者(DanilKhmyrov)のクレジットブロックを追加(`layout.json`・`tools/aula_layout.py` で上流とのバイト一致を検証)（Claude による作業）。
- OLED(Aula)枠 `drivers/t214-aula/` の新設（windows-switch v0.8.0 のテキスト部分と SHA-256 一覧、`main` のソース一式 `upstream-src/`）、`tools/fwfetch/`（実機からの取り出し・照合ツール。2026-11-18 に Rust で作り直し）と混入検査 `tools/check_no_proprietary.py`（Claude による作業）。
- `build/`（型番別のビルド済み置き場）、`tools/build/`、`build-fwfetch.yml`、`build-all-drivers.yml` の組み立て・コミット段（Claude による作業。2026-11-18、ユーザー steck0714 の指示）。fwfetch の Rust 依存は `tools/fwfetch/THIRD-PARTY.md`。
- 2026-11-19: `drivers/t214-hoag/SwitchFan` を、旧版(DriverVersion 13)から ruje0504-2/Windows-for-Switch-Drivers `c5ae935`(DriverVersion 33)へ差し替え。`switchfan.c` の先頭クレジットブロックは新しい出典に更新(旧版にあった CPU 目標 1497.6 MHz の `CPU_TARGET_KHZ` は上流の v33 にも含まれている)。GPU ブリッジ用ヘッダは mesa-switch-woa のコミット固定で CI が取得する（Claude による作業。ユーザー steck0714 の指示）。
- 2026-11-19: `drivers/t214-hoag/SwitchPowerButton/src/core_voltage.h` を追加。`SwitchFan/src/t214/emc_windows.h`(上流 `c5ae935` と同一)が `#include` する、MAX77620 担当ドライバとの IOCTL 契約ヘッダ(MIT)。差し替え時に漏れていて、CI「build-lite-gpu」の SwitchFan が `file not found` で失敗していた。出典は ruje0504-2/Windows-for-Switch-Drivers `c5ae935` の `drivers/SwitchPowerButton/src/core_voltage.h`(上流の内容のまま・無改変。dongrez1990-cloud 版とも同一)。上流のままの参照コピーは `reference/windows-for-switch-drivers/` にも置いた(固定コミットと SHA-256 は同 README)。このヘッダを実装する側(`\Device\SwitchCoreVoltage` を作る switchpwrbtn)は、下の 2026-11-19 の行で同じ上流コミットへ更新した(Claude による作業。ユーザー steck0714 の指示)。
- 2026-11-19: `drivers/t214-hoag/SwitchPowerButton` を、旧版(DriverVersion 5、PMIC/GIC の wake 割り込み経路 `irq_route.h` あり)から ruje0504-2/Windows-for-Switch-Drivers `c5ae935`(DriverVersion 8 = INF 1.0.0.8、S0 のポーリング方式。SwitchFan と同じコミット)へ差し替え。`src/`・`tests/`・INF は上流のまま(`switchpwrbtn.c` は先頭に W4T-CREDIT ブロックを付けただけ)で、`core_voltage.h` / `core_voltage_control.h` / `test-core-voltage.c` / `physical-poll-20261118.json` が増える。`\Device\SwitchCoreVoltage` を作って SwitchFan の `IOCTL_SWCORE_EMC_VOTE` を受けるのはこのドライバ。旧版だけにあった `irq_route.h`、`tests/test_irq_route.c`、`tests/test-wake-callbacks.py` は上流に無いが、参考用に残す(ビルドにも CI にも使わない。`test-wake-callbacks.py` は 1.0.0.8 では失敗する。詳細は `drivers/t214-hoag/SwitchPowerButton/LEGACY.md`。旧版は git 履歴にも残る。上流は wake 割り込みを含む SC7 実験をデフォルトのツリーから分離している: `ca60e5d`)。上流の説明では DriverVersion 8 は「S0 のポーリング。PMIC/GIC の wake 割り込みと SC7 は実装しない」(Claude による作業。ユーザー steck0714 の指示)。
- 2026-11-19: OLED(Aula)向けに `tools/check_swbatt_bridge.py` を追加し、`drivers/t214-aula/README.md` と `build-aula-gpu.yml` の説明を更新(swbatt のブリッジ ABI と mesa-switch-woa `c77f8a6` の対応を確認。`swbatt.c` は変更していない)（Claude による作業。ユーザー steck0714 の指示）。
- 統合・整理、HWID/DSDT 静的検査、windows-switch 互換メモ、電源ボタン長押し(HoldSasMs)の移植、Erista GPU の取り込みと GPCPLL ロック検出修正、電源コールバック検査（Claude による作業。ユーザー steck0714 の指示と所有物に基づく）。

- 2026-11-19: ファームウェアを「ビルドに入れず、あとから読み込む」方式に変更。`tools/fwfetch/`(利用者自身の SD からファームウェアを取り出して照合・配置するツール)は、Switchroot(L4T / Android 系)のファームウェア取得の仕組みが元(Switchroot: https://gitlab.com/switchroot 、ミラー https://github.com/switchroot 。単体のリポジトリは無く、どのリポジトリのどのスクリプトかは未特定。ユーザーの申告に基づく)。このリポジトリの Rust 版への書き直しと拡張は steck0714 ([steck0714/W4T-Windows-Drivers](https://github.com/steck0714/W4T-Windows-Drivers))。`fwfetch --deploy-drivers`、GPU プローブ/レンダー INF からのファームウェア同梱の除去、Erista/Lite の GPU ワークフローで `.sys` を常にビルド・署名する変更、起動時タスクの `-DriverDir` 対応を追加(Claude による作業、ユーザー steck0714 の指示)。
- 2026-11-20: `reference/hayato41200/`(hayato41200/Windows-for-Switch `2e818b8` と Windows-for-Switch-Drivers `28ff74c` の全体を、上流のまま無改変でスナップショット。GPL-2.0)と、`build/HAC-001/hayato41200/`(Drivers の `kits/` の再配布用の写し。上流の `.cer` は除外)を追加。上流が頻繁に非公開になるため(Claude による作業。ユーザー steck0714 の指示)。
- 2026-11-24: `reference/hayato41200/` と `build/HAC-001/hayato41200/kits/` を上流の最新へ差分更新(Windows-for-Switch `2e818b8`→`ba7def6`、Windows-for-Switch-Drivers `28ff74c`→`3d32f29`)。引き続き無改変(Claude による作業。ユーザー steck0714 の指示)。
- 2026-11-24: `reference/ruje0504-2/mesa-switch-woa/tegra-x1-wddm/` を `b1596cc`→`16e0b75`(1112 ファイル、バイナリなし)、`reference/ruje0504-2/winx/` を `0d797d1`→`36197a3` へ差分更新。引き続き無改変(Claude による作業。ユーザー steck0714 の指示)。
- 2026-11-20: 上流の参照コピーを追加(いずれも無改変): `reference/l4t-nvgpu-extra/`(CTCaer/switch-l4t-kernel-nvgpu `1ae0167` の追加分、MIT)、`reference/linux-nouveau-v6.12/`(Linux v6.12 の nouveau)、`reference/ruje0504-2/mesa-switch-woa/`(`tegra-x1-wddm/` のみ、`b1596cc`)、`reference/ruje0504-2/winx/`(`0d797d1`、ビルド済みバイナリは除外)。TegraGpu の PDE / MMU / ACR の照合用。各 `README.md` と `MANIFEST.sha256`(Claude による作業。ユーザー steck0714 の指示)。

- 2026-11-26: fwfetch が Switchroot の配布物(`bl31.bin`、分割された `switchroot/install/l4t.00`・`l4t.01`…)を Switch に入れずに読み取り専用で読めるようにした(Switchroot との共存は不可のため)。DriverVer 自動増加(`tools/ci/stamp_driver_ver.py`)、Switch 上の更新スクリプト(`tools/testsign/Update-SwitchDrivers.ps1`)、固定のテスト証明書を作る `make-signing-cert.yml` を追加(Claude による作業、ユーザー steck0714 の指示)。

## 含めないもの
Broadcom ファームウェア、NVIDIA の GPU / XUSB ファームウェア、`bl31.bin`、秘密鍵。ファームウェアは `tools/fwfetch/` が利用者の実機（Switchroot を入れた SD）から取り出す。ビルド済みの `.sys` / `.exe` は 2026-11-18 から `build/` に置いてよい。

## 2026-11-18 追加（スリープ / HDMI の参照）
| 参照 | 出典 | ライセンス |
|---|---|---|
| `reference/atf/`（`plat_psci_handlers.c`, `tegra_def.h`） | CTCaer/switch-l4t-atf `ed2ef6be`（ARM Limited / NVIDIA / CTCaer） | BSD-3-Clause |
| `reference/nvidia-dc/dp.c`、`SwitchDisplay/src/dp_link.h`（移植） | CTCaer/switch-l4t-kernel-nvidia `76e6d489`（NVIDIA CORPORATION / CTCaer） | GPL-2.0 |
| `SwitchSleep` / `lpi.asl.inc` の根拠 | hekate `bootloader/l4t/l4t.c` `8e1392df`（CTCaer）、Switchroot NX DT（Billy Laws / CTCaer） | GPL-2.0 |
| `reference/nvidia-dc/`（`dc` 全体） | CTCaer/switch-l4t-kernel-nvidia `76e6d489`（NVIDIA CORPORATION / CTCaer） | GPL-2.0 |
| `reference/hekate-l4t/`、`reference/atf/plat-nvidia-tegra/` | CTCaer/hekate `8e1392df`、CTCaer/switch-l4t-atf `ed2ef6be` | GPL-2.0 / BSD-3-Clause |
| `reference/ms-pep/` | microsoft/Windows-driver-samples `d49bb7d7`（Microsoft） | MS-PL |

## 2026-11-19 追加（README のクレジット整理で見つかった抜け）
| 参照 | 出典 | ライセンス |
|---|---|---|
| GPU 電圧表 GPUB01_NA_CVB_TABLE（`drivers/soc/tegra/tegra210-dvfs.c`）、Wi-Fi / PCIe の参照 | [CTCaer/switch-l4t-kernel-4.9](https://github.com/CTCaer/switch-l4t-kernel-4.9) `2d0059fd3167a8df756de2aa0489d4aa70a9fc15`（NVIDIA CORPORATION、CTCaer、Switchroot）。`drivers/*/TegraGpu/NOTICE` | GPL-2.0 |
| GM20B レジスタ定義 `hw_*_gm20b.h`（無改変、`drivers/t210-icosa/gpu/GM20B-Diagnostic/regs/nvgpu/`） | [OE4T/linux-nvgpu](https://github.com/OE4T/linux-nvgpu) `l4t/l4t-r32.7.6` `7fbefcbf4b39643ab414454e6e4154865b333757`（NVIDIA CORPORATION） | MIT |
| UEFI 側のパッチ（`drivers/t214-aula/upstream-src/patches/`） | [imbushuo/NintendoSwitchPkg](https://github.com/imbushuo/NintendoSwitchPkg) `09c3ade4`、[tianocore/edk2](https://github.com/tianocore/edk2)（Intel Corporation の `LaffStd.c` 由来フォント、ARM Limited / Linaro / Red Hat / Andrei Warkentin / Bingxing Wang、naehrwert）。`drivers/t214-aula/NOTICE.md` | BSD-2-Clause-Patent ほか |
| WDDM 割り当ての参照 | [microsoft/graphics-driver-samples](https://github.com/microsoft/graphics-driver-samples) `de4a2161`（Microsoft） | MIT |
| KMDF / NetAdapterCx の参照（コードなし） | [microsoft/Windows-Driver-Frameworks](https://github.com/microsoft/Windows-Driver-Frameworks)、[microsoft/Network-Adapter-Class-Extension](https://github.com/microsoft/Network-Adapter-Class-Extension)（Microsoft） | MIT |
| SwitchWOA の ACPI 前提、Vulkan 進捗 | [ruje0504-2/winx](https://github.com/ruje0504-2/winx)（ruje0504-2） | 各リポジトリに従う |
| OLED 上流のビルド時取得物（本リポジトリには含めない） | [mstorsjo/llvm-mingw](https://github.com/mstorsjo/llvm-mingw)、[KhronosGroup/Vulkan-Headers・Vulkan-Loader](https://github.com/KhronosGroup)、[PowerShell/Win32-OpenSSH](https://github.com/PowerShell/Win32-OpenSSH) | 各自のライセンス |
| 上流スナップショット(無改変) | `reference/hayato41200/`、`build/HAC-001/hayato41200/` | hayato41200/Windows-for-Switch `293bba2`、hayato41200/Windows-for-Switch-Drivers `17804f0` | hayato41200 / GPL-2.0(各 `LICENSE`、ファイルごとの SPDX) |
| 上流スナップショット(無改変) | `reference/l4t-nvgpu-extra/`、`reference/linux-nouveau-v6.12/` | CTCaer/switch-l4t-kernel-nvgpu `1ae0167`、torvalds/linux `v6.12` | NVIDIA(MIT)/ Linux・nouveau(GPL-2.0、各ファイルの SPDX) |
| 上流スナップショット(無改変) | `reference/ruje0504-2/mesa-switch-woa/`、`reference/ruje0504-2/winx/` | ruje0504-2/mesa-switch-woa `6ce02936`(`tegra-x1-wddm/`、tgd3d-vulkan)、ruje0504-2/winx `5fd4994b`(hdh001-hekate-sd) | ruje0504-2 / ファイルごとの SPDX(winx は GPL-2.0-only) |
- 2026-11-25: 参照スナップショット(`reference/hayato41200/`、`build/HAC-001/hayato41200/kits/`、`reference/ruje-0504-2/mesa-switch-woa/tegra-x1-wddm/`)を上流の最新(hayato41200 `293bba2`/`17804f0`、ruje0504-2 mesa-switch-woa `68c4dd3`)へ更新。ビルド対象の `drivers/` は、上流が変わった分だけを三者比較(旧スナップショット・W4T・最新)で取り込み、W4T独自の修正は残した。ruje0504-2 系(t214-hoag)は DriverVer が上流の方が新しいドライバだけ更新。
- 2026-11-25: `drivers/t210-icosa/drivers/SwitchPowerButton` を、hayato41200/Windows-for-Switch-Drivers `15862ba`(1.0.4.0: 再起動(R2P)・PMIC 電源オフ・高速スタートアップ対策)を土台に、W4T 独自の「電源ボタン長押し(HoldSasMs / hold_sas.h)」と「スリープ停止・再開(SelfManagedIoSuspend/Restart)」を載せて 3者マージした(INF 1.0.4.1)。三者の基準は上流 `e6f0672`。キット `Switch-PowerButton` に `FastStartup-On/Off.cmd` を追加し、`Reset.ps1` を上流の版(`-Mode FastStartup`)に更新、ログ先は `%SystemDrive%` に変更。ビルド(WDK)と実機は未確認(Claude による作業。ユーザー steck0714 の指示)。
- 2026-12-10: hayato41200/Windows-for-Switch-Drivers main `da18c18`(GPU 0.23.5・SwitchRender・SwitchIdd・SwitchDisplay 1.11.5 ほか)を `drivers/t210-icosa` へ、ruje0504-2/Windows-for-Switch-Drivers `hdh001-winarm-bounded-write` `88f80ab`(SwitchSio 0.2.8.1・Tegra210I2c 1.0.0.12 の `.rc` ビルド手順と owner-baseline)を `drivers/t214-hoag` へ、W4T の独自修正を残して取り込んだ。hayato41200/Windows-for-Switch `83a5d7d`(R447/R448)の DISP(SWOA0E01)・GPU0(SWOA0F01)ノードを `acpi/t210/icosa/hayato-swoa.asl.inc` として追加(既定オフ)。詳細は `_UPSTREAM-SYNC-20261210-ja.md`(Claude による作業。ユーザー steck0714 の指示)。
- 2026-12-12: hayato41200/Windows-for-Switch-Drivers main `19e1826`(da18c18 以降の 2026.12.11 / 2026.12.12)のうち、`drivers/t210-icosa` に未反映だった分を取り込んだ: SwitchCenter 0.12.0〜0.13.0(`app/SwitchCenter/src/` の Devices / MainForm / Program / TrayApp / UefiUpdate / csproj と新規 SdLoaderUpdate.cs)、SD ローダー(`drivers/Tegra210Sdhc` の SDH0.asl / SDH0-Test.asl / sd-acpi-chainloader.zig と `kits/Switch-Sd` の SDLOADAA64*.EFI・README。SD を固定ディスクにして C: にページファイルを置ける、`_RMV`=0 と子デバイス SDMM)、`release/notes/2026.12.11.md`・`2026.12.12.md`。いずれも W4T 側に独自修正のないファイルで、上流のまま置き換えた。switchcpu 1.0.0.6(自動クロック)・switchfan 1.0.0.5(TMP451 復帰・なだらかなファン曲線)は、W4T 独自のスリープ停止・再開を残した形で既に取り込み済みであることを三者比較で確認した(差分は W4T のクレジット欄とスリープ処理のみ)。上流の全ブランチ(drivers 53本・Windows-for-Switch 12本)を確認し、main にない内容は無し(release-2026.12.x は main を一部省いたリリース用ブランチ)。Windows-for-Switch は `83a5d7d`(R447/R448)から変更なし。ビルド(WDK / .NET)と実機は未確認(Claude による作業。ユーザー steck0714 の指示)。
- 2026-12-12: ruje0504-2 の参照スナップショットを上流の最新へ更新(無改変・Claude による作業。ユーザー steck0714 の指示): `reference/ruje-0504-2/mesa-switch-woa/tegra-x1-wddm/` を `1dbc9e57` → tgd3d-vulkan `f5327b6f`(349 コミット。KMD 0.1.0.161 と tgd3d の統合ベースライン。`tools/ci/mesa-switch-woa.rev` と `external/mesa-switch-woa/` は既にこのコミットで一致)、`reference/ruje-0504-2/winx/` を `36197a3` → hdh001-hekate-sd `5fd4994b`(156 コミット。Iowa/Aula/Icosa/Hoag の 4 基板ソース準備)。W4T のビルド対象は変えていない: ruje0504-2/Windows-for-Switch-Drivers の hdh001-winarm-bounded-write `88f80ab` は 12-10 に取り込み済みの最新、winx が抱える `WindowsDrivers/t214/Hoag/drivers` のコピーは SwitchBattery 1.0.0.17 を除き W4T(t214-hoag)の方が新しいか同じ(Fan 1.0.0.38 対 1.0.0.11、GPU 1.0.0.12 対 0.1.0.59 ほか)。winx の新規分(`WindowsDrivers/t214/Common` の Iowa/Aula 共通 Fan・Battery・Audio 1.0.0.x、`Common/SwitchJoyCon`、`t210/Icosa` の SPB 電源バックエンド、SwitchBattery 1.0.0.17)は上流自身が『受け入れ済みの基準を自動では置き換えない候補・実機検証待ち』としているため、ビルドには取り込んでいない。

## 2026-12-15 追加（Lite のスリープ: ruje0504-2 の SC7 実験の取り込み）
- 出典: ruje0504-2/Windows-for-Switch-Drivers の `codex/sc7-neon-fixes`(d2cc567、65996f3、606b122、2026-11-14〜11-18)。ruje0504-2 の `sc7-test`(中断した初版、2026-11-07)は、同じ内容を置き換えたものとして取り込んでいない。
- 取り込んだもの(drivers/t214-hoag): `Tegra214Power`(PoFx PEP。MIT、既定ではビルドされない)とそのホストテスト、`Tegra210Gpio` の SC7 コンテキスト保存・復帰、`TegraXusb` の SC7 開始処理、`SwitchFan/src/backlight.h`、関連ホストテスト。
- 取り込めなかったもの: `SwitchFan`、`Tegra210I2c`、`SwitchPowerButton`、`SwitchBattery`、`SwitchRtc`、`SwitchSensor`、`SwitchLiteTouch` の変更と `common/display_idle.h`。
  オーナー承認済みの hdh001 側の修正(基点以降 108 コミット)と約 49 箇所で重なるため、`drivers/t214-hoag/docs/hdh001/sc7-pending/` に差分パッチのまま保存した(適用していない)。
- 参照元(ruje0504-2 の資料が参照): Microsoft WDK `pep_x.h`、ms-iot/imx-iotcore の `mx6pep`(MIT)、Switchroot / LineageOS Nintendo TF-A 85081cab、CTCaer/hekate `bootloader/l4t/l4t.c`。

## 2026-12-16 追加（Erista の PEP 骨組み）
- `drivers/t210-icosa/drivers/Tegra210Power/`、`acpi/t210/icosa/pep.asl.inc`: ruje0504-2 の `Tegra214Power`
  （MIT、`codex/sc7-neon-fixes`）を Erista 向けに改名・チップ判定変更し、`EnableIdle` ゲート
  （既定オフ）を追加したもの。元作者: ruje0504-2。
- 2026-12-21: hayato41200/Windows-for-Switch-Drivers main `93709a6`(`19e1826` 以降の 2026.12.21: 画面 1.13.43 の GPU モード〈実験的・初期値オフ〉、GPU 0.23.13、SwitchCenter 0.15.1、SwitchPatcher 0.7.2、タッチ 1.0.0.9、Switch-Watch / Switch-Render / Switch-Display キット、mesa のライセンス一覧)を `drivers/t210-icosa` へ、W4T の独自修正を残して(ファイルごとの 3-way)取り込んだ。README / README-ja は従来どおり適用していない。ruje0504-2/mesa-switch-woa tgd3d-vulkan `f5327b6f` → `6ce02936`(KMD の通常割り当て上限を RAM から決める、DVFS の PMIC をDispatchGate の外へ、runtime 所有コンテキストの間接パケット。ハード未使用の候補)は、`reference/ruje-0504-2/mesa-switch-woa/` を無改変で更新し、`tools/ci/mesa-switch-woa.rev` を同じコミットにした(`external/mesa-switch-woa/` の 11 ファイルは新旧で同一)。詳細は `_UPSTREAM-SYNC-20261221-ja.md`(Claude による作業。ユーザー steck0714 の指示)

## UEFI(winx)側の構成要素とライセンス
`winx-test` の `snapshot/NintendoSwitchPkg/NOTICE.winx.md` からの転載(原文は英語)。パスはそのパッケージ内のもの。

| Component | Where | License | Notes |
|---|---|---|---|
| NintendoSwitchPkg (Ben (Bingxing) Wang / imbushuo, 2019-2021) | whole tree | GPL-2.0 (`LICENSE`); per-file: GPL-2.0+, GPL-2.0, BSD-2-Clause-Patent, old "BSD License" headers (Apple, Linaro, Microsoft, Andrei Warkentin derived), or no header (= repository license) | Upstream: https://github.com/imbushuo/NintendoSwitchPkg, base commit `09c3ade` |
| EDK2 (TianoCore / Intel) | `Drivers/EhciDxeTegra/*` (copy of `MdeModulePkg/Bus/Pci/EhciDxe`); build-staged `Drivers/XhciDxeTegra/*` (copy of `MdeModulePkg/Bus/Pci/XhciDxe` at the pinned `edk2-stable202611`) | BSD-2-Clause-Patent | The XHCI staging script only renames the module and GUID; upstream sources and their SPDX headers are preserved. Neither driver uses NVIDIA UEFI driver source. Text: `LICENSES/BSD-2-Clause-Patent.txt` |
| hekate (CTCaer) | ported into `Drivers/EhciPciEmulationDxe/PciEmulation.c` (PLLU/UTMIPLL/UTMIP PHY init, bm92t36 I2C transfer, VBUS), `Drivers/SdMmcDxe/SdMmc.c` (SDMMC1 power-up, pad calibration, vendor setup), `Drivers/FanDxe/FanDxe.c` (fan/regulator/GPIO) | GPL-2.0-only, Copyright (c) 2018-2024 CTCaer | https://github.com/CTCaer/hekate (checked against master `45cd81e`). Register sequences are ported; those files are therefore GPL-2.0-only as a whole. |
| hekate memory map / L4T contract | `Include/Device/MemoryMap.h` comments, `Tools/Bl33/bl33_stub.S`, `Tools/make-bl33.py` | interface facts read from hekate `bootloader/l4t/l4t.c` | No hekate code copied; `bl33_stub.S` and `make-bl33.py` carry `BSD-2-Clause-Patent` headers. |
| Linux kernel / coreboot | comments only (`bm92t36` extcon behaviour, address maps) | GPL-2.0 | Behaviour was followed and referenced; if you verbatim-copied code from these, it is GPL-2.0 too (compatible). |
| hayato41200 (Windows-for-Switch, Windows-for-Switch-Drivers) | `Drivers/UsbPowerAuditDxe/*`, `AcpiTables/Dsdt/Dsdt.asl` (XHC0, SWOA devices), `patches/edk2/*`, `Firmware/README.md`, `WindowsDrivers/*`, `docs/hayato41200/*` | GPL-2.0 (each repository ships `LICENSE`) | https://github.com/hayato41200/Windows-for-Switch and https://github.com/hayato41200/Windows-for-Switch-Drivers (snapshots of 2026-10-27). Copied/ported as is; the XhciDxe patch is re-made for edk2-stable202402 (BSD-2-Clause-Patent file). No NVIDIA firmware is included. |
| ruje0504-2/Windows-for-Switch-Drivers (T214 Hoag snapshot) | `WindowsDrivers/t214/Hoag/*`, related T214 ACPI and WinX consumers | GPL-2.0 (`WindowsDrivers/t214/Hoag/LICENSE`) | Vendored from the local submodule checkout at source revision `ebdddd8bf7f64dff0a42951d0e10b696c87a3f0d`; the snapshot is included directly because GitHub did not resolve the external commit URL. Upstream hardware reports remain attributed to that project and are not WinX validation. |
| hayato41200/Windows-for-Switch-Drivers (T210 snapshot and SwitchAudio source) | `WindowsDrivers/t210/Icosa/*` | GPL-2.0 (`WindowsDrivers/t210/Icosa/LICENSE`) | T210 source archive and SwitchAudio-signable archive supplied for this port; the T210 source archive has no Git metadata, so no upstream commit is claimed. |
| hayato41200/Windows-for-Switch-Drivers (2026-11-12 update) and steck0714/Windows-for-Switch-Drivers import kit (2026-11-13) | `WindowsDrivers/t210/Icosa/drivers/{SwitchWlan,SwitchWifiProbe}`, `kits/{Switch-Wlan,Switch-Wifi-Probe}`, `tools/Build-Driver-WiFiCx.ps1`, `docs/Erista-and-Lite-Wifi.md`, `app-hayato/*`, updated `SwitchAudio` and `Tegra210Sdhc` | GPL-2.0 (`WindowsDrivers/t210/Icosa/LICENSE`) | `switchwlan` (WiFiCx) 0.6.13 and the old probe renamed `switchwprobe` are new files that overwrite nothing. Not built here; Erista runtime behavior relies on upstream's reports. |
| ruje0504-2/Winx, ruje0504-2/Windows-for-Switch-Drivers, ruje0504-2/mesa-switch-woa | reference only (T214 Hoag drivers already vendored; GM20B/Mesa work informs `gpu/`) | GPL-2.0 / see each repo | No mesa-switch-woa code is copied. |
| DanilKhmyrov/windows-switch, brunostjohn/ios-on-switch-lmao | reference only (EL2 shim / UEFI-patch approach; XUSB host sleep/wake notes) | GPL-2.0 | No code copied in this revision. |
| winx-gm20b source archive | `WindowsDrivers/t210/Icosa/gpu/GM20B-Diagnostic/*` | MIT where the file SPDX header says MIT; NVIDIA-derived register headers keep their own notices | Source archive supplied for review; experimental S0-S2 only, not loaded in Windows or validated on Switch hardware. See its retained `NOTICE.md`. |
| DanilKhmyrov/windows-switch (e724426, 2026-11-13) | `third_party/DanilKhmyrov-windows-switch/*` (EL2 shim, swbatt/swhid/touchread, INF/build scripts, card-setup tools, 25 NintendoSwitchPkg patches); `patches/danil-bootopt-register-windows-bootmgr.patch` applied to `Library/PlatformBootManagerLib/PlatformBm.c` | GPL-2.0 (`third_party/DanilKhmyrov-windows-switch/LICENSE`) | Mariko OLED (HEG-001) project. Only the bootopt patch was applied; the other 24 do not apply to this tree. Test certificates there are public certs only (no private keys). |
| ruje0504-2/mesa-switch-woa (`tgd3d-vulkan`, 94cc811) | `WindowsDrivers/gpu/mesa-switch-woa/{tegra-x1-wddm,src/nouveau/tgd3d,src/nouveau/vulkan/nvkmd/windows}` | MIT (Mesa terms) plus per-file licenses in `tegra-x1-wddm/LICENSES` | Subset only, not the 500 MB Mesa tree. Experimental, GPU hardware-validated on Lite only. |
| brunostjohn/ios-on-switch-lmao (b2bbe4d8, 2026-11-10) | `third_party/ios-on-switch-lmao/*` (hardware-programming reference: XUSB host, BPMP, DFLL, SMMU, power/EMC, PD, battery, DP, I2C/GPIO/SPI, GM20B headers) | GPL-2.0-only for project code; MIT / BSD-2-Clause-Patent per-file SPDX; Linux-derived files keep GPL-2.0 | Reference only: IOKit/Bazel code, not built here. The NVIDIA XUSB firmware blob was removed from this copy. |
| ruje0504-2/Winx `sc7-test` (2026-11-07) | `experimental/sc7-test/*` | GPL-2.0 | SC7 experiments kept out of the default tree on purpose (upstream isolated them from the default Lite tree). |
| steck0714/winx `unified` | `WindowsSetup/*` (login fix, driver inventory scripts) | GPL-2.0 | PowerShell helpers; not run here. |
| winx modifications | patch `winx-bl33.patch` on top of upstream | GPL-2.0-only (BSD-2-Clause-Patent where the file header says so) | `Tools/test-fan-trace`, `Tools/test-rtc` have no header: GPL-2.0-only. They do **not** include hekate sources (run against a hekate checkout). |

## 2026-12-22 追加
| 参照 | 出典 | ライセンス |
|---|---|---|
| `acpi/t214/aula/`(`test` / `winx-test`) | DanilKhmyrov/windows-switch のパッチを imbushuo/NintendoSwitchPkg `09c3ade` に適用したもの | BSD(ファイル先頭)+ GPL-2.0(パッチ分) |
| `tools/aula/build_danil.sh`(`winx-test`、ビルド時に取得) | DanilKhmyrov/windows-switch v0.8.1(ソースと配布ローダー)、tianocore/edk2 `edk2-stable202102`、imbushuo/NintendoSwitchPkg | GPL-2.0 ほか |
| `build.sh`(`winx-test`、ビルド時に取得) | steck0714/winx、ruje0504-2/winx、hayato41200/Windows-for-Switch(-Drivers)、tianocore/edk2、pbatard/efifs・ntfs-3g、rhboot/grub2、ncroxon/gnu-efi | 各自のライセンス |

DanilKhmyrov/windows-switch の README は、上記のほか Switchroot(BL31、Mariko の BPMP ファームウェア手順)、steck0714/winx と ruje0504-2(Wi-Fi・Bluetooth・音声ドライバ、PCIe / XUSB の立ち上げ)、hayato41200(xHCI の ACPI、BM92T)、CTCaer(hekate、kernel-4.9)をクレジットしている。

## 同梱・リンクされるライブラリ
- Mesa のビルド成果物関連(`drivers/t210-icosa/mesa/licenses/`): Mesa、Khronos Vulkan-Loader、MinGW-w64 runtime、winpthreads、llvm-mingw、zlib。DXVK(doitsujin)。
- `tools/fwfetch` の Rust クレート(各クレートの作者。詳細は `tools/fwfetch/THIRD-PARTY.md`): adler2 2.0.1, block-buffer 0.10.4, bzip2 0.6.1, cfg-if 1.0.5, cpufeatures 0.2.17, crc32fast 1.5.5, crypto-common 0.1.7, digest 0.10.7, flate2 1.1.11, generic-array 0.14.7, getrandom 0.3.4, itoa 1.0.19, libbz2-rs-sys 0.2.7, libc 0.2.191, lzma-rs 0.3.0, memchr 2.8.3, miniz_oxide 0.9.1, proc-macro2 1.0.107, quote 1.0.47, r-efi 5.3.0, serde 1.0.229, serde_core 1.0.229, serde_derive 1.0.229, serde_json 1.0.154, sha2 0.10.9, simd-adler32 0.3.10, syn 3.0.10, typenum 1.20.1, unicode-ident 1.0.27, version_check 0.9.5, wasip2 1.0.1+wasi-0.2.4, wit-bindgen 0.46.0, zlib-rs 0.6.8, zmij 1.0.23。

## ソースの著作権表示に出てくる権利者
NVIDIA Corporation、Intel Corporation、ARM Limited and Contributors、Linaro、Microsoft Corporation、Apple、Google、Red Hat、Collabora、Broadcom、HiSilicon、Samsung、Juniper Networks、Sun Microsystems、Lucent Technologies、David M. Gay、Free Software Foundation、TianoCore and contributors、The Chromium OS Authors、The Android Open Source Project、The Rust Project Developers、Bingxing Wang、CTCaer、naehrwert、fincs、Andrei (Andrey) Warkentin、Francisco Jerez、Billy Laws、Michael Trimarchi、Marek Vasut、David Rheinsberg、Ezekiel Bethel、langerhans、Mesa Switch port contributors、winx contributors。

個々の表示と年は各ファイルの先頭が正。参照コピー内のファイルにだけ出てくる権利者は、ここに漏れている可能性がある。

## ブランチ内に登場するリポジトリ一覧
出典のほか、コメントや文書で触れているだけのものも含む。

- [apple-oss-distributions/xnu](https://github.com/apple-oss-distributions/xnu)
- [Atmosphere-NX/Atmosphere](https://github.com/Atmosphere-NX/Atmosphere)
- [brunostjohn/ios-on-switch-lmao](https://github.com/brunostjohn/ios-on-switch-lmao)
- [CostelaCNX/hekate-cnx](https://github.com/CostelaCNX/hekate-cnx)
- [CTCaer/hekate](https://github.com/CTCaer/hekate)
- [CTCaer/l4t-hardware-soc-t210](https://github.com/CTCaer/l4t-hardware-soc-t210)
- [CTCaer/switch-l4t-atf](https://github.com/CTCaer/switch-l4t-atf)
- [CTCaer/switch-l4t-kernel-4.9](https://github.com/CTCaer/switch-l4t-kernel-4.9)
- [CTCaer/switch-l4t-kernel-nvgpu](https://github.com/CTCaer/switch-l4t-kernel-nvgpu)
- [CTCaer/switch-l4t-kernel-nvidia](https://github.com/CTCaer/switch-l4t-kernel-nvidia)
- [CTCaer/switch-l4t-platform-t210-nx](https://github.com/CTCaer/switch-l4t-platform-t210-nx)
- [danfromtico/mesa-switch](https://github.com/danfromtico/mesa-switch)
- [DanilKhmyrov/windows-switch](https://github.com/DanilKhmyrov/windows-switch)
- [devkitPro/deko3d](https://github.com/devkitPro/deko3d)
- [doitsujin/dxvk](https://github.com/doitsujin/dxvk)
- [HansKristian-Work/vkd3d-proton](https://github.com/HansKristian-Work/vkd3d-proton)
- [hayato41200/Windows-for-Switch](https://github.com/hayato41200/Windows-for-Switch)
- [hayato41200/Windows-for-Switch-Drivers](https://github.com/hayato41200/Windows-for-Switch-Drivers)
- [imbushuo/Coreboot](https://github.com/imbushuo/Coreboot)
- [imbushuo/NintendoSwitchPkg](https://github.com/imbushuo/NintendoSwitchPkg)
- [KhronosGroup/Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers)
- [KhronosGroup/Vulkan-Loader](https://github.com/KhronosGroup/Vulkan-Loader)
- [KhronosGroup/Vulkan-Tools](https://github.com/KhronosGroup/Vulkan-Tools)
- [limine-bootloader/limine](https://github.com/limine-bootloader/limine)
- [LineageOS/android_device_nintendo_nx](https://github.com/LineageOS/android_device_nintendo_nx)
- [LineageOS/android_hardware_nintendo_arm-trusted-firmware](https://github.com/LineageOS/android_hardware_nintendo_arm-trusted-firmware)
- [microsoft/D3D9On12](https://github.com/microsoft/D3D9On12)
- [microsoft/graphics-driver-samples](https://github.com/microsoft/graphics-driver-samples)
- [microsoft/Network-Adapter-Class-Extension](https://github.com/microsoft/Network-Adapter-Class-Extension)
- [microsoft/Windows-Driver-Frameworks](https://github.com/microsoft/Windows-Driver-Frameworks)
- [microsoft/Windows-driver-samples](https://github.com/microsoft/Windows-driver-samples)
- [microsoft/WSL2-Linux-Kernel](https://github.com/microsoft/WSL2-Linux-Kernel)
- [ms-iot/imx-iotcore](https://github.com/ms-iot/imx-iotcore)
- [mstorsjo/llvm-mingw](https://github.com/mstorsjo/llvm-mingw)
- [ncroxon/gnu-efi](https://github.com/ncroxon/gnu-efi)
- [Nemirtingas/OpenXinput](https://github.com/Nemirtingas/OpenXinput)
- [NVIDIA/nvgpu](https://github.com/NVIDIA/nvgpu)
- [NVIDIA/open-gpu-doc](https://github.com/NVIDIA/open-gpu-doc)
- [NVIDIA/open-gpu-kernel-modules](https://github.com/NVIDIA/open-gpu-kernel-modules)
- [NVIDIA/tegra-pinmux-scripts](https://github.com/NVIDIA/tegra-pinmux-scripts)
- [OE4T/linux-nvgpu](https://github.com/OE4T/linux-nvgpu)
- [OE4T/linux-tegra-4.9](https://github.com/OE4T/linux-tegra-4.9)
- [pbatard/efifs](https://github.com/pbatard/efifs)
- [pbatard/ntfs-3g](https://github.com/pbatard/ntfs-3g)
- [PowerShell/Win32-OpenSSH](https://github.com/PowerShell/Win32-OpenSSH)
- [RefindPlusRepo/rEFInd](https://github.com/RefindPlusRepo/rEFInd)
- [rhboot/grub2](https://github.com/rhboot/grub2)
- [ruje0504-2/mesa-switch-woa](https://github.com/ruje0504-2/mesa-switch-woa)
- [ruje0504-2/Windows-for-Switch-Drivers](https://github.com/ruje0504-2/Windows-for-Switch-Drivers)
- [ruje0504-2/winx](https://github.com/ruje0504-2/winx)
- [shinyquagsire23/Switch-Linux](https://github.com/shinyquagsire23/Switch-Linux)
- [steck0714/mesa-switch](https://github.com/steck0714/mesa-switch)
- [steck0714/NintendoSwitchPkg](https://github.com/steck0714/NintendoSwitchPkg)
- [steck0714/W4T-Windows-Drivers](https://github.com/steck0714/W4T-Windows-Drivers)
- [steck0714/Windows-for-Switch-Drivers](https://github.com/steck0714/Windows-for-Switch-Drivers)
- [steck0714/winx](https://github.com/steck0714/winx)
- [systemd/systemd](https://github.com/systemd/systemd)
- [theofficialgman/switch-l4t-kernel-nvidia](https://github.com/theofficialgman/switch-l4t-kernel-nvidia)
- [tianocore/edk2](https://github.com/tianocore/edk2)
- [torvalds/linux](https://github.com/torvalds/linux)
- [WOA-Project/Lumia950XLPkg](https://github.com/WOA-Project/Lumia950XLPkg)
- [switchroot/android](https://gitlab.com/switchroot/android)
- [switchroot/kernel](https://gitlab.com/switchroot/kernel)
