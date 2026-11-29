# winx-bl33-builder

Nintendo Switch (Erista 優先) 用 `bl33.bin` を **edk2-stable202611** で 0 から作るビルダー。
steck0714/winx を土台に、hayato41200 / ruje0504-2 を参照リポジトリとして毎回取得する。

## 使い方
    sudo apt-get install -y git python3 python3-venv build-essential uuid-dev gcc-aarch64-linux-gnu acpica-tools
    ./build.sh            # EfiFs(NTFS/exFAT/ext4/XFS/Btrfs/F2FS/EroFS)入り
    ./build.sh --no-fsdrv # FAT のみ
結果: `out/bl33.bin`, `out/bl33.bin.sha256`, `out/sources.txt`(取得コミット), `out/build.log`

## 方針
- 毎回 `work/` を消して全部取り直す。キャッシュ・「あればスキップ」分岐なし。取得/パッチ/移行ルールの失敗は即停止。
- steck0714 のツリーは 202402 風の DSC と新しい FDF が混在 → `tools/migrate_edk2_202611.py` が規則ごとに変換し、
  空振り（0件変更）はエラー。`tools/check_refs.py` が INF 参照の存在を検査。
- EfiFs v1.13 と GRUB / gnu-efi はコミット固定＋照合。
- `make-bl33.py --verify`、XUSB ファーム GUID 非混入チェック、SHA256 出力。

## 追加した機能 (patches/0001-touch-screenshot-osdetect.patch)
1. タッチ操作中はマウスカーソルを出さない: タッチドライバが指を置くたびに MouseCursorDxe の `HideForTouch` を呼び、
   カーソルを消して、実マウスが動くか押されるまで再表示しない。デバイスパス判定は `IsDevicePathEnd` に修正。
   メニューは従来どおりタップで項目選択・実行。
2. スクリーンショット: 保存先を「リムーバブル媒体」優先→無ければ書込可能な任意の FAT ボリュームへフォールバック
   （SD が RemovableMedia=FALSE を返す場合に保存できなかった）。
3. OS 検出: entries.ini が無くても、全ボリュームの `\EFI\Microsoft\Boot\bootmgfw.efi`、`\EFI\BOOT\bootaa64.efi`、
   Ubuntu/Fedora/GRUB 等を探して起動項目に追加（0バイト・ディレクトリは除外、既存項目と重複しない）。
4. ビルド修正: MouseCursorDxe に DevicePathLib、SidebandButtons.c のインクルード順。

## 未確認
実機での動作は未確認（ビルドと静的検証のみ）。SWITCH_EXCFB(FbExceptionHandlerLib)は 202611 未対応。

## snapshot/
`snapshot/NintendoSwitchPkg` は実際のビルドが読んだ winx のファイルだけ（tools/make_snapshot.py で抽出）。パッチと202611移行を適用済み。
FDF は EfiFs v1.13 の事前ビルド済みバイナリ(`efi_drivers/efifs-1.13-aa64`, SHA256照合可)をイメージに入れる。
ビルドはビット単位では再現しない（同じ入力でも数バイト違う）。

## 手動インストール（WinPE）— 自動インストールはしない
OSの自動インストールは入れていません。失敗したときに手で直せるよう、WinPE から 1 手順ずつ実行する方式のままです。
- `extras/`（ビルドで `out/winpe-installer/` にもコピー）: 添付の WinPE 手動インストーラー一式
  （`winpe/installer/Winx-Install.cmd` ほか、`docs/winpe-installer-ja.md`）。中身は未変更。
- ファーム側: 起動メニューのOS検出は、目印 `\WINX_INSTALL_HERE.txt`・`\winx-install\Winx-Install.cmd`・`\sources\boot.wim`
  のどれかがあるボリュームの Windows 系ローダーを「WinPE installer (manual) - <パス>」という別項目で出します。
  選んで起動するのは常に手動です。インストール済みの Windows と混ざりません。
- WinPE インストーラー自体は、Windows / WinPE / 実機で未実行（同梱の文書のとおり）。
