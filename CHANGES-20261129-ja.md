# 更新 2026-11-29（steck0714/W4T-Windows-Drivers `winx` ブランチとの差分だけ）

使い方: ブランチのルートに展開して上書き。`LICENSE` / `CREDITS.md` は触っていません。

## 古かったので更新
- `build.sh` — WinPE 手動インストーラー一式を `out/winpe-installer/` にコピー
- `tools/migrate_edk2_202611.py` — 上流の最新（winx 2a081e2）に対応: FDF の旧パス3つを変換、DSDT の重複定義は「ちょうど1回」の数え上げ検査に変更
- `patches/0001-touch-screenshot-osdetect.patch` — 上流が取り込んだ分（DevicePathLib、インクルード順）を外し、WinPE 手動項目を追加
- `snapshot/NintendoSwitchPkg/Library/PlatformBootManagerLib/SwitchBootEntries.c` — 上のパッチ適用後（WinPE 手動項目つき OS 検出）
- `snapshot/SOURCES.txt` — 取得コミットを最新（winx 2a081e2）に更新
- `README.md` — 手動インストール（WinPE）の節、snapshot の説明

## 足りなかったので追加
- `tools/make_snapshot.py` — snapshot の抽出スクリプト
- `extras/winpe/installer/.gitattributes` — `.cmd` を CRLF に固定（LF だと goto/call のラベルが外れることがある。元の WinPE zip に入っていたのにブランチに無かった）

## 入れていない／要確認
- ブランチの `snapshot/NintendoSwitchPkg/Drivers/a` は1バイトの空ファイル（ゴミ）。削除してよいはず。
- 実機・WinPE での動作は未確認。

## 追加（GitHub Actions）
- `.github/workflows/build.yml` — push（winx）/ PR / 手動実行で `./build.sh` を走らせ、`bl33.bin`・SHA256・取得コミット・WinPE インストーラー・ビルドログを artifact に出す。
  手動実行では EfiFs 入り/なしを選べる。毎回全部取り直す（キャッシュなし）。
- 確認: ブランチにこの zip を重ねた状態で `build.sh` を空の環境から実行し、成功・静的検証 OK・XUSB 非混入を確認。
  workflow は YAML 構文のみ検査（GitHub 上での実行は未確認）。
