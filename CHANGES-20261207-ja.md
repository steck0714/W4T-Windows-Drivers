# 更新 2026-12-07（`winx-test` ブランチ）

## 追加
- `patches/0003-switch-arch-timerlib.patch` — TimerLib を、周波数 19.2 MHz 固定の `SwitchArchTimerLib`（NintendoSwitchPkg/Library 新規）に差し替え（DSC の `TimerLib|` 1行）。
  上流 winx 2a081e2 にそのまま当たり、`tools/migrate_edk2_202611.py` も通る。
- `snapshot/NintendoSwitchPkg/` — 新ライブラリ2ファイルと DSC の `TimerLib|` 1行だけ反映（下の「要確認」のため、snapshot の再生成はしていない）。
- `tools/timer-check/` — TimerLib の検査用 UEFI アプリ、専用 DSC、QEMU 実行スクリプト（`run-qemu.sh`）。
- `README.md` — 「TimerLib」の節。

## 確認
- `./build.sh` フルビルド OK（edk2-stable202611、`-Werror`、警告なし）。QEMU の UEFI Shell で 27 項目 PASS（SwitchArchTimerLib 版・本家版）。
- 実機・bl33.bin の起動は未確認。

## 要確認（今回は触っていない）
- `patches/` と `snapshot/` が食い違っている。`build.sh` が作る bl33.bin には次が入らない／入る:
  - `SwitchBootEntries.c` の Rescue (WinPE) 項目（`mWinPeLoaders`、boot.wim だけを WinPE 判定にする変更）。snapshot と `tools/check_rescue.py` はこれを前提にしているが、`patches/0001` に無い。
  - `patches/0002`（I2cLib の BUSY 待ち 50 ms 打ち切り）は snapshot に未反映。
  - snapshot の DSC/FDF は `ArmGicDxe.inf` のまま（ビルドは `ArmGicV2Dxe.inf` に変換する）。
  - `RescueSdBoot.c` は snapshot にあるが、どのパッチにも無く、INF にも載っていない。
