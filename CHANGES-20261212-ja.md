# 更新 2026-12-12（`winx-test` ブランチ）

## 0xc000000f（`\switchroot\winx\windows` からの Windows 起動）
- 原因（推定）: Windows Boot Manager は起動ボリュームの**ルート**の `\EFI\Microsoft\Boot\BCD` を自前の FAT パーサで開く。
  `\switchroot\winx\windows\EFI` の下にある BCD は見つからない。
- 対策: `tools/winx-remap/WinxRemapDxe`。`\switchroot\winx\windows\` 配下の EFI を起動すると、Block I/O の読み出し結果の上だけで
  ルートの `EFI` を `switchroot\winx\windows\EFI` に向ける。ファイルは移動もコピーもしない。該当セクタへの書き込みでは元の 32 バイトに戻す
  （空きスロットを使った場合は「削除済み 0xE5」で戻る）。FAT32 のみ。ExitBootServices 後の Windows には影響しない。
- `build.sh` は常に bl33.bin に組み込む。`out/WinxRemapDxe.efi` は UEFI Shell から `load WinxRemapDxe.efi` でも使える。
- QEMU（`tools/winx-remap/run-qemu.sh`）4 ケース PASS。確認は EDK2 の FatDxe で行った。**実物の bootmgfw.efi と実機は未確認。**

## 実機データ取得アプリ（読み取り専用、`./build.sh --gpu-probe`）
- `out/XusbProbe.efi`（新規）: XhciDxeTegra 用。PMC / CAR / PADCTL / xHCI（クロックが有効な時だけ）/ PMIC / BM92T / BQ24193 / XUSB ファームのヘッダ。
  `\XusbProbe.txt` に保存。
- `out/GpuProbe.efi` 1.1: **1.0 の不具合 2 件を修正**。GPU レールとして CPU レール（I2C 0x1B）を読んでいた（正しくは 0x1C）。
  `RST_DEVICES_Y` として `0x2A0`（CLK_ENB_Y_CLR）を読んでいた（正しくは 0x2A4）。
  GPU の電源投入前提（PMC クランプ、CAR リセット、speedo）も出力する。
- 2 つのアプリは QEMU では動かせない（Tegra のレジスタが無い）。ビルドのみ確認。

## GPU（ruje 版の Erista 移植の状況）
- `test` ブランチの `drivers/t210-icosa/drivers/TegraGpu` は、ruje0504-2/mesa-switch-woa f5327b6 を移植済み。
  core/platform/windows の 174 ファイル中 149 は `t214_`→`t210_` の改名を除いて同一。差は主に電源まわり（DVFS、レール仲介、クロック）で Erista 独自。
- `build.py --host-only` PASS（Windows 層のコンパイルと実機は未確認）。
