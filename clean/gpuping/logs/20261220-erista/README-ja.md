# 2026-12-20 Erista 実機ダンプ（GpuPing 0.9、全 9 モード）

同じ Erista 機体。`../20261213-erista/`（0.7）、`../20261219-erista/`（0.8）とは別日の記録です。
この日で初めて `mmio` と `survey` を取得しました。解析は `../../RESULTS-ja.md` の 2026-12-20 の節を参照。

| ファイル | モード | RESULT |
|---|---|---|
| 1-dry.txt | dry | CHECKS_PASSED |
| 2-go.txt | go | OK（BOOT_0=0x12B000A1） |
| 3-info.txt | info | OK |
| 4-falcon.txt | falcon | OK |
| 5-dump.txt | dump | OK |
| 6-fecs.txt | fecs | FALCON_DID_NOT_RUN（GPCCS が 0xBADF3000） |
| 7-ring.txt | ring | OK |
| 8-mmio.txt | mmio | OK（FECS 13 項目・GPCCS 6 項目を完走） |
| 9-survey.txt | survey | OK（18 ブロックを走査して復元） |

1〜7 は 12/19 と、見出し以外は PMU Falcon のカウンタ類（`+0x02c` `+0x030` `+0x5c8`）だけが違います。
