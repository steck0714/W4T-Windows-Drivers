# 2026-12-25: Windows 起動中のフリーズ対策と横画面の標準化

**実機では未確認。** 今の bl33.bin を控えてから試してください。

## 症状
Windows の読み込み表示が 4 回ほど回って固まる。

## 推定した原因 (コードから。実機ログでは確認していない)
- 以前の既定ビルド (オプションなし) は、SWOA 機器 (タッチ、I2C、センサー SPI4、Bluetooth、オーディオなど) を
  ACPI で Windows に見せる一方、それらの電源とクロックを入れる `UsbPowerAuditDxe` を含んでいなかった。
  クロックが止まった回路を Windows のドライバが読むと CPU が止まる。
- winx には Lite 向けの削減が Erista にも効く箇所があった (クロック元の設定、PMIC の初期化)。

## 変更
- Erista の既定を `--woa` 相当にした。hayato41200 由来の基板初期化を行い、起動メニューは完了を待つ (patch 0013)。
- `tools/hayato_handoff.py` (新規): hayato41200 の Erista 向けクロック表と PMIC 初期化を戻し、PinMuxDxe を入れる。
  Lite / Mariko / OLED は変えない。
- `--ehci` (新規): 以前の EHCI 構成。初期化されない SWOA 機器は ACPI に出さない。
- `--win-landscape` を標準にした。向きは UEFI と同じ (`SWITCH_FB_ROTATE=2`)。戻すのは `--win-portrait`。

## 使う前に
- `tegra21x_xusb_firmware` は無くてもよい。無い場合は UEFI が EHCI に切り替え、Windows にも EHC0 を見せる
  (`tools/ehci_fallback_acpi.py`)。キーボードとマウスが最低限の目標。USB メモリはファームなしの EHCI では
  使えなかったという報告があり、原因は未調査。
- 起動時に青い画面の初期化ログが出て、10 秒以上待つ。
- 横画面では、タッチドライバ (`switchtouch`) の座標が 90 度ずれる見込み (縦画面前提のため)。
- 画面が乱れる場合は `./build.sh --win-portrait`。
- 上の構成でも固まる場合は、別の原因がある。どこで止まったかと、使った bl33.bin の `out/sources.txt` が手がかりになる。
