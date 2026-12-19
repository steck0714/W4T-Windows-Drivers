# 2026-12-19 Erista 実機ダンプ（GpuPing 0.8）

`../20261213-erista/`（GpuPing 0.7）とは別日の記録です。同じ Erista 機体で、モードごとに 1 本ずつ。
`8-mmio` / `9-survey` は未取得です（mmio は 0.8 に実装済み、survey は 0.9 で追加）。取得したら同じ形式で足します。

| ファイル | モード | RESULT |
|---|---|---|
| 1-dry.txt | dry | CHECKS_PASSED |
| 2-go.txt | go | OK（BOOT_0=0x12B000A1） |
| 3-info.txt | info | OK |
| 4-falcon.txt | falcon | OK（PMU で自作プログラムが動作） |
| 5-dump.txt | dump | OK |
| 6-fecs.txt | fecs | FALCON_DID_NOT_RUN（FECS は動作、GPCCS は 0xBADF3000） |
| 7-ring.txt | ring | OK（FECS と GPCCS の両方で動作） |

12/13 のログとの違い: 見出し（0.7 → 0.8）と、`5-dump.txt` の PMU Falcon の一部レジスタ
（`+0x02c` `+0x030` `+0x5c8` `+0xe30` `+0xe38` `+0xeb0` `+0xeb8`）だけ。
それ以外（電源手順・BOOT_0・PTOP・CAPS・SCTL・各モードの結果）は同じ値でした。
違った値はカウンタ類に見えます（確認はしていません）。
