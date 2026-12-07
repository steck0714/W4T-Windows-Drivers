# 更新 2026-12-08（`winx-test` ブランチ）

## 修正
- `patches/0005-boot-entries-winpe-by-path.patch` を追加。`snapshot/` にだけあった `SwitchBootEntries.c` の変更を、実際に bl33.bin に入るようにした。
  - Rescue (WinPE) / WinPE (Lite NV / Lite WR) を、それぞれのパスで一覧に出す（`mWinPeLoaders`）。
  - 「WinPE インストーラ」判定を `\sources\boot.wim` の有無だけにした。マーカーファイルや `winx-install` フォルダがあるだけで、インストール済み Windows が「WinPE installer (manual)」と表示される誤りをなくす。

## 確認
- `./build.sh` フルビルド OK（`make-bl33.py --verify` 静的検査 OK）。ビルド後の `SwitchBootEntries.c` は snapshot と同一。
- 実機は未確認。

## 残り（触っていない）
- snapshot の `I2cLib.c` は patch 0002 未反映、DSC/FDF は `ArmGicDxe.inf` のまま、`RescueSdBoot.c` は INF に載っていない。いずれも build.sh 経由のビルドには影響しない。
