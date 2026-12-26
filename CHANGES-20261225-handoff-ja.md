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
- `--win-landscape` を標準にした (下の追記で取りやめ)。

## 使う前に
- `tegra21x_xusb_firmware` は無くてもよい。無い場合は UEFI が EHCI に切り替え、Windows にも EHC0 を見せる
  (`tools/ehci_fallback_acpi.py`)。キーボードとマウスが最低限の目標。USB メモリはファームなしの EHCI では
  使えなかったという報告があり、原因は未調査。
- 起動時に青い画面の初期化ログが出て、10 秒以上待つ。
- 上の構成でも固まる場合は、別の原因がある。どこで止まったかと、使った bl33.bin の `out/sources.txt` が手がかりになる。

## 追記: 実機で重い・水色画面になった件
実機で「全体が非常に重い (EhciDxeTegra も)」「Windows の表示が出ない」「文字のない水色の画面」が報告された
(軽いのは startup.nsh だけ)。

- 横画面化 (`--win-landscape`) を標準から外した。OS ローダー起動時だけ画面を切り替える処理で、水色画面の
  原因として一番疑わしい (ログでは未確認)。
- `hayato_handoff.py` が `--ehci` にも適用されていたので、基板初期化の構成だけに限定した。
- UEFI が重い原因は未特定。CI が比較用の bl33 を出すので、順に実機で試して切り分ける。

| artifact | 中身 | 軽ければ分かること |
|---|---|---|
| `bl33-erista` | 標準 (基板初期化 + 縦画面) | 重さは横画面化が原因 |
| `bl33-erista-nohandoff` | クロック/PMIC/PinMux 差し替えなし | 差し替えが原因 |
| `bl33-erista-fastinit` | 初期化を早く始め、ログを描画しない | 待ち時間とログ描画が原因 |
| `bl33-erista-ehci` | 基板初期化なし | 基板初期化が原因 |

## 追記 (12/26): XUSB ファームが無いときは xHCI を試さない
`tools/xusb_skip.py`: `tegra21x_xusb_firmware` がどの FAT ボリュームにも無ければ、USB-C 接続先の待ち、VBUS 設定、
XUSB の電源投入を飛ばして EHCI を起動する。以前は EHCI の起動後に BM92T/BQ の設定を元に戻していた点も無くなる。
ファームがある場合の動きは変わらない。実機では未確認。

## 追記 (12/26): 後からファームが読めたら EHCI から xHCI へ切り替える
EHCI で動いている間、SD を 3 秒ごとに最大 40 回確認する (OS の起動が始まると中止)。
`tegra21x_xusb_firmware` が見つかればログを出し、EHCI を切断して登録を外し、xHCI の初期化を実行する。
xHCI が失敗した場合は EHCI を登録し直す。USB メモリ上のファームは対象外 (EHCI を止めると読めなくなるため)。
実機では未確認。

## 追記 (12/26): Windows の横画面を標準に戻す
Erista (内蔵液晶) は指定なしで `--win-landscape` になる。縦に戻すには `--win-portrait`。CI は比較用に `bl33-erista-portrait` も出す。
実機では未確認。

## 追記 (12/26): Windows は縦を標準にする
上の「横画面を標準に戻す」は取りやめ。指定なしは縦 720x1280、横は `--win-landscape`。UEFI (TianoCore) の画面は変えていない。

## 追記 (12/26): xHCI を使うときの重さ対策
`tools/xhci_quiet.py`: 基板初期化と xHCI 起動のログを画面に描かない (`Initializing board and USB...` の 1 行だけ)。
xHCI 成功後の 5 秒ごと 4 回の診断表示も止めた。ログが必要なときは `./build.sh --verbose-init`。
重さの原因がこの描画だというのはコードからの推定で、実機では未確認。

## 追記 (12/26): 3秒ごとのファーム探し直しを削除
上の「後からファームが読めたら EHCI から xHCI へ切り替える」は、重くなるため削除した。
ファームが無ければ EHCI を起動して、そのまま使う。重さが解消するかは実機で未確認。

## 追記 (12/26): EhciDxeTegra の定期読み取りを軽くした
`tools/ehci_poll.py`: bm92t36/bq24193 の読み取りを 0.25 秒ごとから 1 秒ごとにし、3 回続けて読めなければ止める。
重さの原因かどうかは実機で未確認。
