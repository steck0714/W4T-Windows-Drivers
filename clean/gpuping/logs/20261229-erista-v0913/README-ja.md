# GpuPing 0.9.13 (2026-12-29)

Erista 実機の 17 本(HIDREV `0x00022117`)。`GpuPing.txt` と `GpuPing-dma.txt` は同じ内容です。
全部 `RESULT: OK`(`dry` は `CHECKS_PASSED`)ですが、`dma` の RAM→DMEM 転送は終わっていません(`dma: transfer did not finish`、MC `INTSTATUS` は 0)。
まとめは `../../RESULTS-ja.md` の「2026-12-29 `dma` 実機(0.9.13)と 0.9.14」。
