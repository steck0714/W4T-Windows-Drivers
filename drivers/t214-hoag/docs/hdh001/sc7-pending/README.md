# sc7-pending — 適用していない SC7 パッチ(Lite)

出典: ruje0504-2/Windows-for-Switch-Drivers `codex/sc7-neon-fixes`(2026-11-14〜11-18)。
`git diff d9070d7 origin/codex/sc7-neon-fixes -- drivers/<名前>` をそのまま保存したもので、**ビルドにも host テストにも入っていない**。

| パッチ | 内容 | 重なり(3-way で手解決が必要な箇所) |
|---|---|---|
| SwitchFan.patch | ファン / バックライトの SC7 前後の復帰 | 14 |
| Tegra210I2c.patch | I2C コントローラのコンテキスト保存・復帰 | 12 |
| SwitchPowerButton.patch | 電源ボタンでの SC7 復帰 | 9 |
| SwitchBattery.patch | バッテリ(MAX17050 等)の SC7 前後の処理 | 7 |
| SwitchRtc.patch | RTC のアラームでの復帰 | 4 |
| SwitchSensor.patch | SIO(センサ)の対応 | 3 |
| SwitchLiteTouch.patch | タッチの SC7 前後 | (上記と併せて確認) |
| common/display_idle.h + test | ディスプレイ消灯の判定。上のドライバが使う | 呼び出し側が未適用のため、テストも保留 |

## なぜ適用していないか
基点(d9070d7)のあと、`hdh001-winarm-bounded-write` に 108 コミットが入っていて、その中にオーナーが実機で承認した
Tegra210I2c 1.0.0.12、SwitchSio 0.2.8.1、GPIO の割り込み問い合わせの修正(c5ae935)がある。実機とコンパイルなしで手解決すると、
動いている Lite のベースラインを黙って壊すおそれがあるので、保留にした。

## 適用するとき
1. 1 ドライバずつ、`git apply --3way` か手作業で hdh001 側の修正を残して取り込む。
2. 対応する `tests/test-*.py`(このフォルダのパッチに含まれる)をホストで通す。
3. `Tegra214Power` を `BUILD_T214_PEP=1` でビルドし、`EnableSc7=0` のまま実機で C7 / CC6 だけを確認してから SC7 に進む。
