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
