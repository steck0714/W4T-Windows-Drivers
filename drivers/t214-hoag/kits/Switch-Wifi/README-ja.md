# Wi-Fi：Switch Lite の Wi-Fi ドライバー（BCM4356A3 / WiFiCx）

ACPI `SWOA0D01`（WinX の `WifiPrepare.efi` が成功したときだけ見える）に結びつく `switchwifi` を入れる、Windows 側のキットです。ドライバーのソースは `..\..\SwitchWifi`、仕組みと実機結果は `..\..\SwitchWifi\README.md` にあります。

## 中身

| ファイル | 内容 |
|---|---|
| `switchwifi.sys` `switchwifi.inf` `switchwifi.cat` | CI がビルドしてテスト署名したもの（このフォルダーのファイルではなく、ビルドの出力から入る） |
| `Wifi.ps1` | Install / Status / Remove / Firmware |
| `Install.cmd` `Status.cmd` `Remove.cmd` `Firmware.cmd` | 管理者として実行するだけの入り口 |

## 使い方

1. **ファームを用意する（キットには入っていません）。** 自分の Switch の Switchroot（`/lib/firmware/brcm/`）か linux-firmware から `brcmfmac4356A3-pcie.bin` と、基板用の `brcmfmac4356A3-pcie.txt` を、このフォルダー（または `firmware\`）に置く。Lite 用の校正ファイルを別の基板にそのまま使わないこと。
2. `Firmware.cmd` を管理者で実行すると `System32\drivers\SwitchWOA` に置かれる。
3. `Install.cmd` を管理者で実行する。
4. `Status.cmd` で、デバイスの状態、`SwitchWifiReport`、アダプターの状態、ファームの有無を `C:\SwitchWOA-Wifi.txt` に出す。

デバイスが見つからないときは、UEFI/WinX が `WifiPrepare.efi` まで正しく動いたかを先に確認する。
