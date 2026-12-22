# L4T Ubuntu から Windows を入れる（Erista / HAC-001）

**状態: 実機未確認。** Linux 側の処理を小さな偽の Windows イメージで試しただけで、本物の Windows イメージでも Switch でも起動させていません。始める前に SD を丸ごとバックアップしてください。

## できること
`w4t_winsetup.py` は、次を順に行います。

1. Windows 用パーティションを NTFS でフォーマット（**中身は消えます**）
2. `install.wim` / `install.esd` を wimlib で展開
3. SD ドライバー `nvtsdhc` を、オフラインのレジストリにブート開始ドライバーとして登録（`dism /Add-Driver` の代わり）
4. テスト署名の証明書を `Root` / `TrustedPublisher` に登録
5. 残りのドライバーを `W4T\Drivers` に置き、初回起動（specialize）で `pnputil` により導入
6. ESP に `bootmgfw.efi` と BCD（testsigning on）を作成。`switchroot\winx\windows` 側にも同じものを置く

パーティションの作成・移動・サイズ変更はしません。ESP はフォーマットせず、既存の `bootmgfw.efi` / `BCD` は `*.w4t-bak` に退避します。

## 必要なもの
- SD（MBR）に、Windows 用パーティション（種類 `07`、20 GB 以上。40 GB 程度を推奨）と FAT32 の起動パーティション（種類 `0C`）が作成済みであること
- ARM64 の Windows 11 `install.wim` / `install.esd`（22000 / 22621 / 22631）。自分で用意してください。24H2 以降は拒否します
- このリポジトリ（`build/HAC-001` を使います）
- UEFI は `winx-test` ブランチの `bl33.bin`（このスクリプトは hekate / bl33 を置きません）

## 手順（L4T Ubuntu の端末）
```bash
sudo apt install wimtools ntfs-3g python3-hivex
lsblk -o NAME,SIZE,FSTYPE,LABEL,MOUNTPOINT      # パーティション名を確認
wimlib-imagex info install.wim                  # Index を確認
# 対象の 2 つがマウントされていたら umount する

cd W4T-Windows-Drivers
sudo python3 -I tools/l4t-setup/w4t_winsetup.py --wim ~/install.wim --index 1 \
    --windows /dev/mmcblk0p3 --esp /dev/mmcblk0p2 --drivers build/HAC-001 --set-active --check
```
デバイス名は例です。`--check` の表示が正しければ、`--check` を外して実行します。確認のためにパーティション名の入力を求めます。

| オプション | 内容 |
|---|---|
| `--set-active` | 起動パーティションの MBR アクティブフラグを立てる（無いと Windows 内の `bcdedit` が失敗する） |
| `--skip-driver Switch-Gpu` | 指定したドライバーのフォルダーを入れない（繰り返し指定可） |
| `--locale en-US` | BCD とブートの言語（既定 `ja-JP`） |
| `--no-winx-layout` | `switchroot\winx\windows` 側を作らない |

## 注意
- L4T Ubuntu と Windows を同じ SD に置くと片方が壊れた事例があります。L4T は導入作業にだけ使い、バックアップを残してください。
- ファームウェア（Wi-Fi / BT / GPU など）は入りません。起動後に fwfetch を使ってください。
- 初回セットアップ画面（OOBE）では入力手段が必要になる可能性があります（USB キーボードなど）。
- 初回のドライバー導入ログは `%SystemDrive%\W4T\firstboot.log` です。

## 実機で確かめること
- オフライン登録した `nvtsdhc` で SD が読めるか（`INACCESSIBLE_BOOT_DEVICE` が出ないか）。レジストリの配置は virt-v2v の方式を ACPI ID に合わせたもので、Windows では未確認です
- 証明書の `Blob` を Windows が受け付けるか
- specialize での `pnputil` 導入
- 本物の `BCD-Template` から作った BCD で起動するか
- FAT32 の実マウントでの書き込み（試験環境のカーネルに vfat が無く、通常のフォルダーで代用）

## テスト
```bash
sudo apt install wimtools ntfs-3g python3-hivex python3-venv fdisk dosfstools
python3 -m venv --system-site-packages /tmp/venv && /tmp/venv/bin/pip install pytest
sudo /tmp/venv/bin/python -m pytest tools/l4t-setup/tests
```

## 出どころ
- BCD の構成: `drivers/t214-aula/upstream-src/desktop/`（DanilKhmyrov/windows-switch、GPL-2.0）
- オフラインのブートドライバー登録: virt-v2v（`libguestfs-common` の `inject_virtio_win.ml`）のキー配置を参考に書き直し
- 手順の順番: `winx-test` ブランチの `Winx-Install.cmd`
