# 上流最新の取り込み — 2026-11-30 (test ブランチ)

方式: W4T独自修正を消さない3-wayマージ。基準は hayato=209b299(reference/に固定) / ruje=各ファイルの履歴で最も近い版。

## 取り込んだ上流
| 上流 | ブランチ/コミット | 内容 |
|---|---|---|
| hayato41200/Windows-for-Switch-Drivers | main d462dc9 | SwitchCenter 0.11.0 / SwitchPatcher 0.7.0(app/Shared/Ui.cs 追加)、release notes 2026.11.29 |
| 同 | gpu-h3 3e80631 | SwitchGpu 0.20.0 (W0: NVK をシステムの Vulkan ドライバに、GPUコンテキスト11個。ebe0b13=0.19.5 を含む)(H1〜H3、vktest、kits/Switch-Gpu の Cube/D3D/Vk/H3 等 .cmd、mesa/ ビルド環境+NVKパッチ) |
| ruje0504-2/Windows-for-Switch-Drivers | hdh001-winarm-bounded-write afff225 | SwitchWifi DMA 所有者(dma_owner.c/h)、SwitchAudio DMA 退役、SwitchBattery 一時停止クエリ、PowerTray 更新、INF更新 |

## 手動判断
- 残したW4T版: SwitchLiteTouch INF(1.0.1.2)、SwitchSensor INF(0.2.5.0)、docs/hdh001/build-drivers.sh(W4Tの WOA_INCLUDE 方式)。上流の方が古い/方式が違う。
- CI: tools/ci/drivers-t214-{hoag,aula}.json と build_wifi.sh に windows/dma_owner.c を追加(新ファイルのためリンクに必須)。
- 実験ブランチは混ぜていない(別diff): ruje sc7-test / codex/sc7-neon-fixes(Tegra214Power, SwitchTelemetry 等のSC7スリープ実験)、mesa-switch-woa tgd3d-vulkan の TegraGpu 差分(ABIヘッダは無変更、KMD側は W4T と分岐が大きく自動マージ不可)。
- hayato の他の全ブランチ(fan-manual, touch-tap, tv-audio 等)は main に取り込み済みで差分なし。gpu-h1 は gpu-h3 に包含。

## 未確認
ビルド(WDK/ARM64)・実機は未実施。Wifi DMA の host テストはサニタイザ無しで通過(この環境に asan が無い)。

(2026-12-05 の再照合と追加取り込みは `_UPSTREAM-SYNC-20261205-ja.md`)
