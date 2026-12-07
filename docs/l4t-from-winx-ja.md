# winx から L4T Ubuntu / LineageOS を起動・導入する（未検証）

**実機では何も確認していません。** 書いてある事実は switchroot / LineageOS / hekate の公式ページに基づく部分と、推測の部分を分けています。

## 結論
| OS | 公式の起動方法 | winx（UEFI）から直接起動 |
|---|---|---|
| L4T Ubuntu | hekate の ini（`l4t=1`）。hekate が kernel/initramfs/DTB を読み込む | kernel に EFI スタブがあれば GRUB 経由で可能性あり。**まず `check` で確認** |
| LineageOS | hekate の `bootloader/ini/android.ini`（`l4t=1`） | 現実的でない（Android 用の u-boot/`boot.scr`、hekate による DTB 加工と受け渡しが前提） |

LineageOS は hekate 経由で使ってください。以下の「導入手順」と ini 雛形が公式の方法です。

## A. UEFI から L4T Ubuntu を直接起動する（実験）
bl33 の起動メニューは `\EFI\SwitchL4T\grubaa64.efi` を自動検出して「L4T Ubuntu (UEFI direct)」として出します（patch 0006）。

1. PC で kernel を検査する（EFI スタブの有無）:
   `python3 tools/l4t/l4t_uefi.py check <switchroot/ubuntu/Image>`（`boot.img` も可）
   - 終了コード 0: EFI スタブあり → 手順 2 へ。
   - 終了コード 2: EFI スタブなし → GRUB/UEFI からは起動できません。hekate を使ってください。
2. ESP（または FAT のボリューム）に書き出す:
   `python3 tools/l4t/l4t_uefi.py make-grub <ESP のドライブ> --grub <grubaa64.efi>`
   `EFI/SwitchL4T/grub.cfg` と `grubaa64.efi` ができます。
3. SD の `switchroot/ubuntu/` に `Image`、`initramfs`、`tegra210-icosa.dtb` が必要です（名前は `--kernel/--initrd/--dtb` で変更可）。

**未検証・不確実な点**
- kernel に EFI スタブがあるか（この環境では switchroot の kernel を入手できず未確認）。
- ルートは `root=LABEL=SWR-UBU`（ini の `id=SWR-UBU` がファイルシステムのラベル、と公式の設定表にあることからの推測）。switchroot の initramfs が追加の引数を要求する可能性があります（`--extra` で追加）。
- hekate は起動時に DTB を加工します（メモリ・MAC・表示など）。素の DTB のままでは Wi-Fi・表示などが動かない可能性があります。
- GRUB は別途用意が必要です（このリポジトリは grubaa64.efi を同梱しません）。

## B. 公式の方法（hekate）
hekate 6.0.6 以上（Ubuntu Jammy ガイドの要件）。

### SD の用意
1. SD の中身をバックアップ（パーティション作成で全消去されます。emuMMC がある場合も）。
2. hekate: **Tools > Partition SD Card** で FAT32 / Linux(L4T) / Android を作る。FAT32 は導入ファイル用に 6 GB 以上（Ubuntu Jammy ガイド）。Android は約 10 GB 以上（LineageOS ガイド）。
3. Windows 用のパーティション（ESP・NTFS）を残す／後から作る場合は、hekate の枠の外（未割り当て）に作るので、**Windows 側を先に決めてから**割り当ててください（再パーティションで消えます）。

### L4T Ubuntu
1. `download.switchroot.org/ubuntu-jammy/` の 7z を FAT32 のルートに展開（7-Zip。Windows 11 標準の展開は不可、新規フォルダを作らない）。
2. hekate: **Tools > Partition SD Card > Flash Linux**。
   - 展開すると `switchroot/install/` に `l4t.00`、`l4t.01` …のように分割されたイメージができます（FAT32 の 4 GB 制限のため。ユーザー情報。公式ページでは未確認）。Flash Linux はこれらを順に Linux パーティションへ書き込みます。分割ファイルが 1 つでも欠けると失敗するので、全部そろっているか確認してください。
3. **Nyx Options > Dump Joy-Con BT**（先に HOS で Joy-Con をペアリング）。
4. **More Configs** から起動。最初に更新を適用。
5. ini の例（キーは公式の設定表のもの。コメントは `;`、`#` は使わない。キーの間に空行を入れない）:
```
[L4T Ubuntu]
l4t=1
boot_prefixes=/switchroot/ubuntu/
id=SWR-UBU
r2p_action=self
```

### LineageOS（Android 13+、公式手順の要約）
1. hekate で Android 用パーティションを作る（Dynamic: Android 13+ を選ぶ）。
2. SD に置く: `switchroot/install/{boot.img,recovery.img,nx-plat.dtimg}`、`switchroot/android/{bl31.bin,bl33.bin,boot.scr,bootlogo_android.bmp,icon_android_hue.bmp}`（名前・大文字小文字は一致させる）。
3. `bootloader/ini/android.ini`:
```
[LineageOS]
l4t=1
boot_prefixes=switchroot/android/
id=SWANDR
icon=switchroot/android/icon_android_hue.bmp
logopath=switchroot/android/bootlogo_android.bmp
r2p_action=self
```
4. **Flash Android 13+**、**Dump Joy-Con BT**、More Configs で LineageOS を Volume Up 押しながら選んで recovery → Format data → `adb -d sideload <LineageOS zip>`。アドオン（GApps 等）は初回起動前に sideload。

## 出典
- LineageOS: https://wiki.lineageos.org/devices/nx/install/variant1/
- switchroot Ubuntu Jammy: https://wiki.switchroot.org/wiki/linux/l4t-ubuntu-jammy-installation-guide
- switchroot Linux 設定キー: https://wiki.switchroot.org/wiki/linux/linux-boot-configuration
- hekate: https://github.com/CTCaer/hekate
