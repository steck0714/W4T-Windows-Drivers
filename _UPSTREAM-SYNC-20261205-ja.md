# 上流最新の取り込み — 2026-12-05 (test ブランチ)

方式: 前回(11-30)の取り込み時点の上流を基準にした差分を、W4T の独自修正を消さずに適用した。基準は hayato=main d462dc9 + gpu-h3 3e80631 のマージ、ruje=hdh001-winarm-bounded-write afff225。

## 取り込んだ上流
| 上流 | ブランチ/コミット | 内容 | 反映先 |
|---|---|---|---|
| hayato41200/Windows-for-Switch-Drivers | main f3c7756 (gpu-h3 02ada97 を含む) | SwitchGpu 0.21.2(W1: Windows 描画の cached readback、Zink 経由の OpenGL、MME shadow RAM 初期化)、W2(30分ソーク/スリープ復帰/回復チェック: kits/Switch-Gpu の Soak/SleepCheck/RecoverCheck/GL/GLLoop/Present .cmd と Gpu.ps1)、SwitchCenter 0.11.1(再起動後の hekate の行き先を選ぶ RestartTarget)、SwitchPatcher 0.7.1(Switchroot のインストールファイルからファームを取る FirmwareChecklist/SwitchrootImage)、mesa の NVK パッチ更新、release notes 2026.12.4 | drivers/t210-icosa |
| ruje0504-2/Windows-for-Switch-Drivers | hdh001-winarm-bounded-write 839c8c9 (afff225 から 53 コミット) | SwitchFan 1.0.0.38、SwitchWifi 0.5.9.0、nvtsdhc Lite 0.5.1.12(+verify-deployment.py、build-arm64.py)、Tegra210I2c 1.0.0.11、SwitchLiteTouch 1.0.2.0、SwitchSio(SwitchSensor) 0.2.6.0、SwitchAudio 1.0.0.12、SwitchBattery 1.0.0.16、docs/hdh001 の実機結果、README の実機結果表 | drivers/t214-hoag |

## 手動判断
- 前回「上流の方が古い」ため残した INF を、上流が新しくなったので上流の版に更新: SwitchLiteTouch 1.0.1.2 → 1.0.2.0、SwitchSensor(switchsio.inf) 0.2.5.0 → 0.2.6.0。switchtouch.c の DriverVersion は元から 7 で変更なし。W4T 側の注記コメント(retired display-idle experiment)は残した。
- drivers/t214-hoag/README.md: 実機結果表の2か所の衝突は上流側を採用(W4T 側の行は ruje の旧版の記述だった)。
- drivers/t214-hoag/tools/Build-Driver.ps1: W4T の force-include 処理と上流の nvtsdhc ビルドID(liteDump)処理を両方残した。上流は `drivers\Tegra210Sdhc\winarm\nvtsdhc.rc` と書くが、W4T の配置に合わせて `Tegra210Sdhc\winarm\nvtsdhc.rc` に直した。
- hayato の README / README-ja は適用しない: drivers/t210-icosa/README*.md は W4T 独自の文書(Erista Wi-Fi の説明)で、hayato の README とは別物。
- 範囲外: t214-aula は別の上流(DanilKhmyrov/windows-switch)。t214-hoag の docs/hdh001/build-drivers.sh は前回どおり W4T 版を残した。ruje/hayato の他の実験ブランチは混ぜていない。

## 確認したこと
- 適用後の drivers/t210-icosa の drivers/SwitchGpu・kits/Switch-Gpu・mesa・release・docs・app/SwitchCenter は hayato main と一致(W4T のクレジットブロックを除く)。残る差は _KEPT-LOCAL-FIXES.txt のファイルと SwitchPatcher の Hekate.cs(Rescue項目)のみ。
- drivers/t214-hoag の SwitchAudio / SwitchBattery / SwitchFan / SwitchWifi / Tegra210I2c / Tegra210Sdhc は ruje の最新と一致(クレジットブロックを除く)。

## 未確認
ビルド(WDK/ARM64)・実機は未実施。新しいテスト(tests/ 以下)は実行していない。一部のテストは上流のリポジトリ配置(`drivers/<名前>/`)を前提にしており、W4T の配置(`t214-hoag/<名前>/`)では相対パスの調整が要る可能性がある(docs/hdh001/tests/test-ftm4.py は調整済み)。
