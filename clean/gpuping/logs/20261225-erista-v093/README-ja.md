# 2026-12-25 GpuPing 0.9.3 の実機ログ（Erista、同じ機体）

10 本: 1-dry, 2-go, 3-info, 4-falcon, 5-dump, 6-fecs, 7-ring, 8-mmio, 9-survey, 10-soc-froze-at-SOR0。
- dry〜survey は完走（`RESULT` 行あり、復元まで到達）。
- **soc は SOR0 の最初のレジスタ（`0x54540000`）を読もうとしたところで固まった**（最後の行が `soc: reading : 0x54540000`、`RESULT` なし）。
解析は `../../RESULTS-ja.md` の 12/25 の節を参照。
