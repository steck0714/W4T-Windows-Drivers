# 2026-12-22: UART-B の ACPI ID を SWOA0A01 に変更

- `tools/acpi_uart2.py` を追加し、`build.sh` で常に適用する(全プロファイル)。`\_SB.UAR2` の `_HID` を `NVDA0100` → `SWOA0A01`。
- 理由: Windows ARM64 の標準ドライバが `NVDA0100` を掴むと、クロックの無い UART-B に触れて SError になる恐れがある(Mariko で報告あり)。
- Joy-Con を使う場合は W4T-Windows-Drivers(test)の `switchjoy`(`SWOA0A01` と `NVDA0100` の両方に対応)を入れる。
  入れなければ「不明なデバイス」になるだけで、UART には触れない。
- 確認: steck0714/winx と ruje0504-2/winx の DSDT に適用できること(2回目は変更なし)。ファームウェアのビルドと実機は未確認。
