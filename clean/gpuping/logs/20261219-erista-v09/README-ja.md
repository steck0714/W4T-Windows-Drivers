# 2026-12-19 Erista 実機ダンプ（GpuPing 0.9、`mmio` と `survey` を含む）

同じ Erista 機体で、モードごとに 1 本ずつ。`../20261219-erista/`（0.8、7 モード）と同じ日の別バージョンの記録です。
`mmio` と `survey` はこのフォルダが初出です。

| ファイル | モード | RESULT |
|---|---|---|
| 1-dry.txt | dry | CHECKS_PASSED |
| 2-go.txt | go | OK（BOOT_0=0x12B000A1） |
| 3-info.txt | info | OK |
| 4-falcon.txt | falcon | OK |
| 5-dump.txt | dump | OK |
| 6-fecs.txt | fecs | FALCON_DID_NOT_RUN（FECS は動作、GPCCS は 0xBADF3000。リング前なので想定どおり） |
| 7-ring.txt | ring | OK（FECS と GPCCS の両方で動作） |
| 8-mmio.txt | mmio | OK（FECS 13 件・GPCCS 6 件すべて完了、CAPS の自己確認も一致） |
| 9-survey.txt | survey | OK（読み取りのみ。最後に PMC_ENABLE 復元） |

1〜7 は 0.8 のログと見出し以外同じ値です（`5-dump.txt` の PMU Falcon `+0x02c` `+0x030` `+0xe30` `+0xe38` `+0xeb0` `+0xeb8` はカウンタ類に見える差。確認はしていません）。
