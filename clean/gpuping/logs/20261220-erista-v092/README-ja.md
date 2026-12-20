# 2026-12-20 夜 GpuPing 0.9.2 の実機ログ（Erista、同じ機体）

9 本: 1-dry, 2-go, 3-info, 4-dump, 5-fecs, 6-ring, 7-mmio, 8-survey, 9-soc。
（提出時の 1 本目は 404 のエラーページで中身がなかったため除外。dry は 4 番目のファイルにあった。）

- 全モード完走。**`soc` は固まらず `soc: done` まで到達**（0.9.1 の固まりは Host1x の連続読みが原因だった）。
- go / info / dump / fecs / ring / mmio / survey は 0.9.1 と同じ結果（PTIMER の開始値などカウンタ類のみ違う）。
- fecs モード単体では GPCCS が `0xBADF3000`（PRI リング未初期化）、ring モードでは両 Falcon が動く、という前日までの結果も再現。
解析は `../../RESULTS-ja.md` の 0.9.2 の節を参照。
