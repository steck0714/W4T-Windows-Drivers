# 更新 2026-12-19（`winx-test` ブランチ）: UEFI側で外部ストレージのファイルを選んで転送・閲覧できる `StorageXfer.efi`

## 追加
- `tools/storage-xfer/StorageXferApp/`（新規UEFIアプリ）と `tools/storage_xfer.py`（`NintendoSwitchPkg/Application` へ取り込み、DSCに登録）。
- `build.sh`: 毎回 `out/StorageXfer.efi` を作る（FVには入れない。bl33.bin は変わらない）。CIの `bl33` アーティファクトにも `out/StorageXfer.efi` を追加。
- README.md / README_ja.md に使い方の節を追加。

## できること
SDカード・USBメモリ・USB接続のHDD/SSDを一覧し（NTFS/exFAT/ext2-4/XFS/Btrfs/F2FS/EROFS は既存のEfiFsで読み取り）、ファイル/フォルダを選んで
FAT（SD・FAT32のUSB）へコピーする。読み戻しCRC32照合、同名の確認、4GiB超の `.001/.002` 分割、容量不足時の後始末、テキスト/16進ビューアつき。
操作は Switch のボタン（上/下/決定）、USBキーボード、タッチ。

## 検証
- QEMU（AAVMF + USBマスストレージ: ext4 / NTFS / FAT32）で、ext4→FAT（6ファイル・20.2MiB、サブフォルダ・空ファイル・`:?` を含む名前）と NTFS→FAT がバイト一致。
- 4.29GiBのファイルが `.001`（4,294,901,760B）＋`.002` に分割され、結合後のSHA-256が元と一致。
- 宛先の容量不足は `Volume Full` と報告し、書きかけのパートと不完全な分割セットを削除する。
- `./build.sh` のフルビルド（bl33.bin 生成まで）が通る。

## 未確認・制限
- **Switch実機では未確認**（タッチ座標・ボタン入力・SDカード/USBの実デバイスでの速度は実機で要確認）。
- 書き込めるのはFATのみ（EfiFsが読み取り専用のため）。BitLocker/LUKS/LVM/ZFS は不可。
- コピー先のFATでは、コピー元の更新日時が保存されない場合がある（ファームのFATドライバ次第。ベストエフォート）。
