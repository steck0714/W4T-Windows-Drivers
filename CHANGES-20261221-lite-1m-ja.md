# 2026-12-21: Lite も Erista と同じ 1024 KiB の bl33.bin にする

- Lite にも `SWITCH_BIGFD=1` を付け、出力を 921,600 B から 1,048,576 B (Erista と同じ) にした。
- `--lite-unbound` の出力名も `out/bl33.bin` にした。**このファイルは書き込まないこと** (目印は `out/DO-NOT-FLASH.txt`)。
- 実機で使う Lite は `--lite-target=<自分の SD の winarm-target.h>` でビルドする。
- 確認: `--lite --lite-unbound --win-landscape` と `--woa --erista-gpu --win-landscape` のビルドが完走。実機は未確認。
- `out/` は毎回消えるので、Erista と Lite を両方作るときは間に `bl33.bin` を別の場所へ移す。
