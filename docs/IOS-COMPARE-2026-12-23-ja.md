# ios-on-switch-lmao との突き合わせ(2026-12-23)

iOS 側のコードとファームウェアはコピーしていない。WDK ビルドと実機確認はしていない。
ホストテストは 59 PASS / 1 FAIL(Lite SwitchAudio の test-dma-retirement.py。変更前から、ASan ライブラリが無い環境で失敗)。

## 直したもの
| 型番 | 内容 |
|---|---|
| Erista SwitchBattery | 電流と残量が 2 倍に出ていた。充電器が読めないとき VBUS を出さない。役割切替の失敗は再試行 |
| Erista SwitchTouch | スリープで指が押されたまま残る。復帰時とコントローラ再起動後にスキャンを再開 |
| OLED SwitchHid (swhid) | コントローラ再起動後にスキャンを再開 |
| OLED TegraGpu ドック | DP リンクが落ちたら接続し直す(Erista の 4d6146f と同じ) |

## 見て、直さなかったもの
- I2C(Erista)、RTC、電源ボタン、GPIO 割り込み、Joy-Con の入力変換と校正、照度/加速度センサー(Erista)、ファン(Erista): 読んだ範囲では明確な不具合なし。全行の精査ではない。
- Lite SwitchBattery: Erista より安全処理が多い。変更なし。
- 参考: Erista には Lite の充電ポリシー(EN_TERM と安全タイマー)が無い。充電の挙動が変わるので未変更。
- 参考: OLED swbatt の UsbPowerOff は、充電器の復元書き込みが失敗しても VBUS off 扱いにする。
- `drivers/t214-hoag/SwitchTouch` は CI でビルドされない旧版なので未変更。

## 突き合わせていないもの
SD ホスト、オーディオ、Bluetooth / Wi-Fi / XUSB、CPU クロック、電源(Tegra210Power / Tegra214Power)、GPU 本体と表示(上のドック以外)。
