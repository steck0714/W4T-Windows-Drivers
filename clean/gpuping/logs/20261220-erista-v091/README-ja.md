# 2026-12-20 Erista 実機ダンプ（GpuPing 0.9.1、`soc` を含む 10 本）

同じ Erista 機体。0.9.1 で追加した項目（survey の追加ブロック・PTIMER 10/100 ms、mmio の照合項目、新モード `soc`）の初取得です。

| ファイル | モード | RESULT |
|---|---|---|
| 1-dry.txt | dry | CHECKS_PASSED |
| 2-go.txt | go | OK |
| 3-info.txt | info | OK |
| 4-falcon.txt | falcon | OK |
| 5-dump.txt | dump | OK |
| 6-fecs.txt | fecs | FALCON_DID_NOT_RUN（GPCCS は 0xBADF3000。リング前なので想定どおり） |
| 7-ring.txt | ring | OK |
| 8-mmio.txt | mmio | OK（FECS 16 項目・GPCCS 9 項目を完走） |
| 9-survey.txt | survey | OK（追加ブロックを含めて完走・復元） |
| 10-soc-froze.txt | soc | **途中で本体が固まった**（RESULT 行なし。Host1x の走査中） |

`10-soc-froze.txt` の最後の行は `reg 50000004`。ゼロ値は記録しない走査だったため、固まった読み出しは `0x50000008`〜`0x500000ff` のどこか（正確なアドレスは不明）。
0.9.2 で `soc` を直した（`RESULTS-ja.md` の 0.9.1 の節を参照）。
