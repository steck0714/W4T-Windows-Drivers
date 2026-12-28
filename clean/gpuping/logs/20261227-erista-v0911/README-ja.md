# GpuPing 0.9.11 (2026-12-27)

同じ Erista 機体(`HIDREV 0x00022117`)の 1 本。番号は `startup.nsh` の順。実行した `GpuPing.efi` のハッシュは記録がありません。

- `15-repeat.txt`: `repeat` の初の実機ログ。1 回の起動で 10 回とも `restore from stage 0x7` まで進み、`RESULT: OK`、`BOOT_0 0x12B000A1`。
  10 回分の記録値(レール、GPIO6、保存した `CLK_ENB_X` / `PLLP_OUT5`、各手順の値)はすべて同じでした。
