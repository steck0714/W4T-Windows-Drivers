# USB-C ホスト：Switch Lite の tegraxusb

ACPI `SWOA0D02` に結びつく `tegraxusb`（Falcon のメールボックスと USB3 の LFPS）を入れるキットです。xHCI のレジスターと SPI 39 は Windows 標準の USBXHCI が持ち、`tegraxusb` は SPI 40 のメールボックスだけを扱います。ソースは `..\..\TegraXusb`、仕組みは `..\..\TegraXusb\README.md`。

**実機での Windows 動作は未確認です。**

## 前提

- WinX を `-D SWITCH_LITE_XUSB=1` 付きでビルドし、`UsbPrepare.efi` を `Install-LiteSystem.cmd` の隣に置いて `usb` で入れてあること。
- 対応する Switchroot の B01 Falcon ファーム（`Firmware/tegra210b01_xusb_firmware`）は各自で用意する。リポジトリにもキットにも入っていません。
- ポート電源のために `switchbattery` 1.0.0.7 以上。

`UsbPrepare` が失敗すると、Windows は xHCI とメールボックスのデバイスを隠したまま起動します。その場合 `tegraxusb` は現れません。

## 使い方

| ファイル | 内容 |
|---|---|
| `Install.cmd` | `tegraxusb.inf` を入れて状態を出す（管理者） |
| `Status.cmd` | デバイス、ドライバーの記録、USB コントローラー／機器の状態を `C:\SwitchWOA-Xusb.txt` に出す |
| `Remove.cmd` | パッケージを外す |
