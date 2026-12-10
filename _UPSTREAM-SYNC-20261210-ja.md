# 上流最新の取り込み — 2026-12-10 (test ブランチ)

方式: 前回(12-05)の基準点からの差分を、W4T の独自修正を消さずに適用した。全ブランチを確認したうえで、取り込む範囲を決めた。

## 取り込んだ上流
| 上流 | 範囲 | 内容 | 反映先 |
|---|---|---|---|
| hayato41200/Windows-for-Switch-Drivers | f3c7756 → main da18c18(gpu-w3 含む、26 コミット) | SwitchGpu 0.23.5(W3〜W8b3: D3D11 UMD 経由の描画、GPU ハング自己回復、共有テクスチャ、GPU VA 0 のヌルページ)、SwitchRender 0.26.27(新規。Root\SwitchWoaRender の WDDM レンダー専用アダプタ + swrumd UMD + d3dprobe/kmttest)、SwitchIdd 0.1.16(新規。IddCx の間接ディスプレイ)、SwitchDisplay 1.11.5(IDD フレーム受け取り)、kits Switch-Render / Switch-Watch(新規)・Switch-Gpu・Switch-Display、mesa の NVK パッチ更新と DXVK 共有テクスチャパッチ、release notes 2026.12.5、Build-Driver.ps1 の ExtraFiles | drivers/t210-icosa |
| ruje0504-2/Windows-for-Switch-Drivers | hdh001-winarm-bounded-write 88f80ab | SwitchSio(SwitchSensor)0.2.8.1、Tegra210I2c 1.0.0.12、nvtsdhc の SD 実機受け入れ記録、docs/hdh001/owner-baseline-20261204.json。ドライバのソースは前回までに既に最新と一致していたため、残っていた差(リソース `.rc` のビルド手順、owner-baseline の JSON)だけを取り込んだ | drivers/t214-hoag |
| hayato41200/Windows-for-Switch(UEFI/DSDT) | ba7def6 → main 83a5d7d | R447(GPU0 の SPI 157/158 割り込み)、R448(GTDT の Always-on)。DSDT の DISP(SWOA0E01)と GPU0(SWOA0F01) | acpi/(下記) |

## 手動判断
- `tools/Build-Driver.ps1`(t210-icosa): 上流の ExtraFiles(.dll の同梱と署名)を、W4T の ForceInclude・CertThumbprint・NoWarnAsError を残したまま追加した。
- `docs/hdh001/build-drivers.sh` と `tools/Build-Driver.ps1`(t214-hoag): ruje が追加した `<name>.rc` のリソースコンパイル(SwitchSio の SD 用バージョン資源)を追加した。W4T 側の WOA_INCLUDE 方式と liteDump 処理はそのまま。
- ACPI: hayato のドライバ(SwitchGpu = ACPI\SWOA0F01、SwitchDisplay = ACPI\SWOA0E01)が束縛するノードが W4T の DSDT に無かった(W4T の Erista GPU は独自の SWOA0F02)。`acpi/t210/hayato-swoa.asl.inc` と `apply_hayato_patch.py` を追加し、`-D SWITCH_HAYATO_DISPLAY=1` / `-D SWITCH_HAYATO_GPU=1` のときだけ DISP / GPU0 を出すようにした(既定オフ、既存ビルドは変わらない)。GPU0 は R447 の 2 割り込みつき。`SWITCH_ERISTA_GPU`・`SWITCH_LITE_*` と同名のノードなので同時には有効にならない。PWRB の MAX77620 0x3C は `SWITCH_HAYATO_GPU` でも Shared にする(上流 R411)。`apply_gpu_patch.py` を先に実行すること。
- `tools/check_hwid_matrix.py`: SwitchRender / SwitchIdd は Root 列挙(ACPI ノード無し)なので例外に追加。SWOA0E01 / SWOA0F01 の説明を新しいフラグに更新。
- 新規の上流ファイル 16 個(SwitchRender・SwitchIdd の C/C++/ヘッダ)に W4T のクレジットブロックを付けた(tools/check_credits.py)。
- hayato の README / README-ja は前回どおり適用しない。

## 全ブランチの確認結果(取り込まなかったもの)
- hayato41200/Windows-for-Switch-Drivers: 45 ブランチ中、main にまだ入っていないのは release-2026.12.4 の 1 コミット(リリース用で、内容は main に入った版より古い)のみ。他は全て main に取り込み済み。
- ruje0504-2/Windows-for-Switch-Drivers: codex/audio-start-diagnostics、codex/i2c-fifo-timeouts、codex/wifi-report-persistence、main は hdh001 に含まれる。**codex/sc7-neon-fixes(3 コミット、PoFx SC7 PEP / Tegra214Power、11-18)と sc7-test(7 コミット、11-07)は取り込んでいない**: 上流が「中断(paused)」と書いたスリープの実験ブランチで、I2C・GPIO・XUSB・RTC・ファンのコアに触れ、オーナー承認済みの hdh001 の系列と別れているため。W4T のスリープは SwitchSleep(PSCI)側で進めている。必要になったら別途検討する。
- hayato41200/Windows-for-Switch: R447/R448 以外に ACPI へ入っている変更は無い(gpu-irq、sleep-gtdt は main に取り込み済み)。dpalt 系は UEFI 側(Display Port Alt Mode)で、このリポジトリの対象外。
- ruje0504-2/winx(hdh001-hekate-sd、codex/sc7-neon-fixes ほか)、mesa-switch-woa(tgd3d-vulkan f5327b6 は既に tools/ci/mesa-switch-woa.rev のピンと同じ)は変更なし。

## 範囲外・未実施
- GTDT の Always-on(R448: 10 秒の待ちが 332 秒かかった問題の修正)は UEFI(edk2 の Gtdt.aslc)の変更で、このリポジトリには GTDT が無い。steck0714/winx 側で `GTDT_GTIMER_FLAGS` に `EFI_ACPI_6_2_GTDT_TIMER_FLAG_ALWAYS_ON_CAPABILITY` を足す必要がある。
- SwitchRender / SwitchIdd は UMDF・WDDM と mesa(x64、DXVK)の別ビルドで、tools/ci/drivers-t210.json にはまだ入れていない。SwitchRender 用の UMD(swrumd)は x64 ビルドが必要。
- `reference/` と `build/HAC-001/hayato41200/` の無改変スナップショットは更新していない(上流は公開のまま)。
- ドライバのビルド(WDK/ARM64)と実機は未確認。

## 確認したこと
- tools/check_credits.py、check_hwid_matrix.py、check_abi_sync.py、check_acpi_resources.py、check_build_inputs.py、check_no_proprietary.py: 全て通過。
- tools/run_host_tests.sh: 23 件通過。t214-hoag の SwitchSio(test-poll-owner、test-uart-irq、test_sio、test_transport)と Tegra210I2c(test-arb-lost)も通過(この環境に ASan/UBSan が無いため、サニタイザ無しで実行)。
- apply_hayato_patch.py を、apply_gpu_patch.py 適用済みの DSDT と未適用の DSDT の両方で試し、2 回目は「already patched」になることを確認。`iasl` が無い環境のため DSDT のコンパイル(tools/check_dsdt_compile.py)は未実施。
