# 2026-12-26: BUGCODE_USB_DRIVER (0xFE) の対策と切り分け

**実機では未確認。** ビルドと静的チェックだけ通しています。

## 症状
EHCI でも xHCI でも Windows が 0xFE で停止する。

## 変更
- `EHC0` の ACPI に `_CCA = 0` を追加した (`tools/ehci_fallback_acpi.py`)。USB1 の DMA はキャッシュ非コヒーレントで、
  UEFI は NonCoherent として登録し、`XHC0` は宣言済みだったが、`EHC0` には無かった。これは EHCI 側だけの話。
- `./build.sh --ram-4g` (CI の `bl33-erista-ram4g`): 4GB より上の RAM (1.75GB) を OS に渡さない比較用ビルド。
  既定のビルドは変えていない。

## 試し方
1. `bl33-erista` で 0xFE が出るか確認する。
2. 出たら `bl33-erista-ram4g` に替える。出なくなれば、4GB より上への DMA が原因の可能性が高い (仮説)。
3. まだ出るなら、停止画面の 4 つのパラメータが必要。

## 追記 (12/27): hekate 経由の USB 修正 R412H〜R414H を移植
`tools/hekate_usb.py` (hayato41200/Windows-for-Switch 5249fdb より)。PLLU が止まっていれば起動、XUSB_PADCTL のリセット解除、hekate が入れたままの XUSB 電源区画を落とす。xHCI と EHCI の両方の前に実行する。実機で未確認。

## 追記 (12/27): OS への引き渡し時に USB1 外側回路の割り込みを止める
`tools/ehci_irq.py`: SUSP_CTRL の wake 許可と PHY クロック割り込み、VBUS_SENSORS の割り込み許可を落とす。DPC_WATCHDOG_VIOLATION の原因かは未確認。一部のビット位置はレジスタ配置からの推定。実機で未確認。

## 追記 (12/27): R412H〜R414H と割り込み停止を標準から外した
R412H〜R414H を入れた版は UEFI の USB キーボードが遅くなった (実機報告)。`--hekate-usb`、`--ehci-irq` を付けた時だけ入る。標準は 4376b2d8 と同じ構成。

## 追記 (12/27): R412H〜R414H は xHCI の経路だけで実行
ファームが無い EHCI の経路でも実行していたのをやめ、標準に戻した (`--hekate-usb` は廃止)。`--ehci-irq` は指定時のみ。実機で未確認。

## 追記 (12/27): XhciDxeTegra の DMA バッファを write-combined に
`tools/xhci_wc.py`(hayato41200 の edk2 XhciDxe パッチと同じ変更)。属性 0 のままだと Device メモリになる。先に `bl33-xhciwc.bin` として渡した版にだけ入っていて、リポジトリに無かった。実機で未確認。
`--boot-log` を付けると、ボード初期化の表示を SD の `\winx-boot.log` に追記する(`tools/boot_log.py`、調査用で起動が遅くなる)。

## 追記 (12/27): 実機で確認 (Erista)
`./build.sh --boot-log` で作った `bl33-r414-log.bin` で、UEFI の USB キーボードが xHCI で動き、軽かった(実機報告)。Windows は「お待ちください」まで進んだ。デスクトップには未到達で、Windows 側の USB が EHCI か xHCI かは不明。
上の R412H〜R414H (xHCI の経路) と write-combined のバッファを両方含む版。どちらがどれだけ効いたかは切り分けていない。ログなしの通常版は実機で未確認。
同日の続き: 同じ `bl33-r414-log.bin` で Windows まで通り、USB キーボードで文字入力できた(実機報告。打ち始めに少し固まった)。`winx-boot.log` では R414 が XUSB の電源区画を落とし、R243 通過、xHCI が OS に `XHC0` として渡っている。
