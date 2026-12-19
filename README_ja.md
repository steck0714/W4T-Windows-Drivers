# winx-test の最新 (725ef81) との差分のみ

基準: `steck0714/w4t-windows-drivers` の `winx-test` ブランチ先頭 725ef81(2026-12-09)。`winx` ブランチ(0c15f04)は `winx-test` の26コミット手前です。

- `winx-all.patch` … 全変更を1本に。リポジトリ直下で `patch -p1 --binary < winx-all.patch`
- 同じ内容のファイルを、リポジトリと同じパスで同梱(上書きコピーでも適用可)。

## 内容
- `patches/0019-...` `0020-...`: UEFI への switchroot レイアウト対応(`\switchroot\winx\windows\EFI\BOOTAA64.EFI` と `...\EFI\BOOT\BOOTAA64.EFI` の両方を検出)。winx-test には既に 0003〜0018 があるため、前回の 0003/0004 から改番しました。build.sh は `patches/*.patch` を名前順に全部当てるので、0003 のままだと別のパッチと同じ番号になり、順序が不定になります。
- `BOOT_PREFIX` と `SD_LOADER` の両方を設定した場合、SD ローダーは `<prefix>\EFI\BOOT\BOOTAA64.EFI` に置かれます。
- winx-test の既定 Erista ビルドは `SWITCH_ACPI_SD_NVTSDHC=1` でSDホストをACPIに記述するため、`SDLOADAA64*.EFI` は併用しません。0019を含むbl33は `Windows (winx, EFI\BOOT)` を候補にしますが、この起動ファイルからWinX側BCDが選ばれるかは未確認です。WinX側BCDを確実に指定するには、`<prefix>\EFI\Microsoft\Boot` に `bootmgfw.efi` と `BCD` を置き、`Windows (winx bootmgr)` を選びます。
- `Winx-Install.cmd` / `Rescue-Menu.cmd` / `Sync-SwitchrootBcd.cmd` / `winx-install.sample.ini` / `winpe-installer-ja.md`: BOOT_PREFIX 対応、BCD コピーの同期、`.winx-bak*` の除外。
- `OperatingSystems/Windows/Boot/grub.cfg`、`README.winx.md`、`README.md`: 新パスの追記。

## 確認したこと / 未確認
- 確認: 725ef81 の素のツリーに `winx-all.patch` が当たる。0019・0020 は snapshot の元ファイルに当たり、結果が同梱の snapshot と一致。`tools/check_rescue.py` は全項目通過。
- 未確認: 0001〜0018 を順に当てた実際のツリーへの 0019・0020、EDK2 ビルド、.cmd 実行、実機起動。
- 「BCD が bootmgfw.efi と同じフォルダーにあれば読まれる」は未確認。従来パスは残してあります。
- SDローダー(SDLOADAA64*.EFI)は `\EFI\Microsoft\Boot\bootmgfw.efi` 固定。新パスは探しません。
- 上記は外部 SDLOAD を使う構成の制約です。既定 Erista ビルドはSDホストをDSDTに持つ別経路です。両方式を混ぜないでください。
- mesa ヘッダ更新と swbatt/swhid の I2C5 ロック修正3件は含みません。

## StorageXfer.efi（UEFI側で外部ストレージのファイルを選んでコピー・閲覧）

`./build.sh` は毎回 `out/StorageXfer.efi` も作る（ファームウェアのFVには入れない単体のUEFIアプリなので、フラッシュ容量は使わない）。
UEFI Shell（`fsN:\StorageXfer.efi`）か、`.efi` を起動できるブートメニューから実行する。ソースは `tools/storage-xfer/`。

- ファームから見えるボリュームをすべて一覧する: SDカード、USBメモリ、USB接続のHDD/SSD。同梱のEfiFs（`SWITCH_FSDRV`、既定で有効）により
  NTFS / exFAT（Windows）、ext2/3/4・XFS・Btrfs（Linux）、F2FS・ext4・EROFS（Android）を読める。一覧にバス・ファイルシステム・RW/RO・容量・空き・ラベルを出す。
- フォルダを辿り、ファイル/フォルダを**マーク**（1つ・全部・解除）→ **Copy**（クリップボード）→ 保存先フォルダを開いて **Paste**。フォルダは再帰コピー。
- **書き込めるのはFATだけ**（SDカード、FAT32のUSBメモリ）。EfiFsは読み取り専用なので、NTFS/ext4などは「コピー元」として使う。
  FATに使えない文字（`: * ? " < > |`）は `_` に置き換える。4GiB超のファイルは `NAME.001`、`NAME.002` … に分割（メニューで切替。
  Windowsは `copy /b a.001+a.002 a`、Linuxは `cat a.0* > a` で結合）。途中で失敗した分割セットは自動で消す。
- 1ファイルごとに書いたものを読み戻してCRC32で照合する（メニューの「Verify」で切替）。不一致の複製は削除。失敗・中止したファイルが書きかけで残ることはない。
  同名があれば、上書き／スキップ／両方残す／すべて上書き／すべてスキップ／中止を聞く。
  コピー元と同じフォルダに貼り付けた場合は、確認なしで「名前 (1)」の別名で複製する(元は変更しない)。
- 他に、テキスト/16進ビューア、ファイル情報、ファイルのCRC32、フォルダ作成（FAT）、別の `.efi` の実行。
- 操作: Switch本体のボタン（音量+/−/電源＝上/下/決定。SidebandButtonDxe経由）、USBキーボード（`Space` マーク、`A` 全選択、`U` 解除、`C` コピー、`P` 貼り付け、`V` 表示、
  `I` 情報、`M` メニュー、`Tab` ボリューム一覧、`R` 再スキャン、`N` 新規フォルダ、`Backspace`/`Esc` 上へ、`Q` 終了、`F1`/`?` ヘルプ）、タッチ画面（タップで選択、もう一度タップで開く、`[ ]` で
  マーク、下段のボタン）。上/下/決定だけで全機能に届く。

QEMU（AAVMF、ext4/NTFS/FAT32のUSBマスストレージ）で確認済み: ext4→FATとNTFS→FATのコピーがバイト単位で一致、4.29GiBのファイルが `.001`（4294901760B）＋`.002` に分割され
結合後のSHA-256が一致、宛先の容量不足は `Volume Full` と報告して後始末まで行う。**Switch実機では未確認。**
未対応: NTFS/ext4などへの書き込み、BitLocker/LUKS、ファームにドライバが無いもの（LVM、ZFSなど）。
