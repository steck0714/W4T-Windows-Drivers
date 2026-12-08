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

## 追加（L4T / LineageOS）
- `patches/0006-boot-entries-l4t-uefi-direct.patch` — 起動メニューが `\EFI\SwitchL4T\grubaa64.efi` を「L4T Ubuntu (UEFI direct)」として検出。
- `tools/l4t/l4t_uefi.py`（+ `tests/`、venv の pytest 7 件 OK）— kernel の EFI スタブ検査、`grub.cfg` 生成。
- `docs/l4t-from-winx-ja.md` — 導入手順・hekate ini 雛形・不確実点。LineageOS は UEFI 直接起動が現実的でないため hekate 経由。
- 実機未確認。`./build.sh` フルビルド OK（verify OK）。

## 追加（初期化待ち）
- `patches/0007-boot-menu-wait-for-storage.patch` — 起動メニューは開いた時に 1 回だけ SD を走査していた。SD やファイルシステムドライバの初期化が遅いと、再起動するまでエントリが空のままだった。見つかるまで最大約 10 秒（0.5 秒刻み、2 秒ごとに ConnectAll）再試行する。
  - 副作用: SD に OS が無い（走査が空になる）場合も、メニューが出るまで最大約 10 秒かかる。
  - 原因は症状（初期化完了まで待たないと起動できない）からの推定。実機未確認。
- `./build.sh` フルビルド OK。

## 追加（起動時に初期化を先に終わらせる）
- `patches/0008-bds-finish-storage-before-menu.patch` — `PlatformBootManagerAfterConsole` の `ConnectAll` 直後で、起動エントリの走査が成功するまで（最大約 10 秒、2 秒ごとに ConnectAll）待つ。メニューや自動起動はその後に始まるので、初期化の途中で起動して固まる状況を避ける。すでに見つかれば待たない。
- 「青画面」はこのツリーの winx 側コードには見当たらない（hayato 由来の混ぜ込みの可能性）。0008 では消していない。
- `./build.sh` フルビルド OK。実機未確認。
