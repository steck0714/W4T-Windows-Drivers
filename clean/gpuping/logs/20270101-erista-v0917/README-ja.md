# GpuPing 0.9.17 (2027-01-01)

Erista 実機の 17 本(HIDREV `0x00022117`)。`GpuPing.txt` と `GpuPing-dma.txt` は同じ内容です。

- `dma`: 4 ユニット有効化の `PMC_ENABLE` は読み戻しが `0xC0012020` のままで、ビットは立たなかった。
  物理アドレスの最初の転送は終わらず(`DMATRFCMD=0x4600`)、MC の `INTSTATUS` は 0。
- まとめは `../../RESULTS-ja.md` の「2027-01-01」。
