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
