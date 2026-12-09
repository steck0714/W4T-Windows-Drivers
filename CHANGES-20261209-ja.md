# 更新 2026-12-09（`winx-test` ブランチ・点検と修正のまとめ）

## 点検結果
- `patches/0001`〜`0018` を steck0714/winx 最新に `git apply`: 全 18 件成功。
- 見つかった抜け:
  1. `build.sh` 冒頭の usage に `--sd-fast` / `--erista-dock` / `--erista-wifi` / `--joycon` / `--skip-patch` が無かった。
  2. README に新オプション（0016 以降・dock/wifi/joycon）の説明が無かった。
  3. `.gitignore` に `__pycache__` が無く、`tools/l4t/**/__pycache__/*.pyc` がコミットされていた。
  4. 12/9 のコミット（`--erista-dock` / `--erista-wifi` / `--joycon`）が CHANGES の日付ファイルに分かれていなかった。

## 修正（このzipの内容）
- `build.sh`: usage コメントを全オプションに更新（動作は不変、`bash -n` OK）。
- `README.md`: 「ビルドオプション一覧」表を追加、確認状態を明記。
- `.gitignore`: `__pycache__/` `*.pyc` `.pytest_cache/` を追加。
- 本ファイルを追加。

## 最新の追加（12/9 コミットの要約）
- `--erista-dock`: ruje 版土台 + `--woa --erista-gpu`、`SWITCH_BOARD_ERISTA` / `SWITCH_ERISTA_DISPLAY` / `SWITCH_DOCK_DISPLAY`。
- `--erista-wifi`: `SWITCH_WIFI_ERISTA`。ruje 統合時に UEFI が include する WindowsDrivers のヘッダだけ残す修正。
- `--joycon`: `SWITCH_JOYCON` ACPI + `SWITCH_FAN_DUTY=76`。`WinXJoyConInput` の提供ドライバは未実装。

## 適用後に手元で実行すること
    git rm -r --cached tools/l4t/__pycache__ tools/l4t/tests/__pycache__

## 未確認（今回触っていない）
- 実機動作、EDK2 フルビルド（このセッションでは未実行）。
- `snapshot/` の `I2cLib.c`（0002 未反映）、DSC/FDF の `ArmGicDxe.inf`、`RescueSdBoot.c` が INF 未掲載（build.sh 経由には影響なし、CHANGES-20261208 記載の既知事項）。
- 本文 README が参照する `NOTICE.winx.md` はルートに無い（上流 winx 側のファイル、CREDITS.md に記載済み）。
