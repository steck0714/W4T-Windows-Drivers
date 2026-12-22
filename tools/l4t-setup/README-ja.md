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

## Windows PC は不要
L4T Ubuntu の端末だけで、準備からインストールまで進められます。

### 前提
- SD（MBR）に次のパーティションがあること
  - hekate が読む FAT32（`bootloader` フォルダーがある方）
  - 起動パーティション（FAT32、種類 `0C`、500 MB 程度）
  - Windows 用（種類 `07`、20 GB 以上。40 GB 程度を推奨）
- **下の 2 つは、このスクリプトでは作りません。** 使用中の L4T や hekate の領域を縮めると起動できなくなる恐れがあるためです
- インターネット接続と、数 GB 以上の空き容量

### 1. 準備
```bash
cd W4T-Windows-Drivers
bash tools/l4t-setup/prepare.sh      # 必要なパッケージと fwfetch(Rust 1.85 以上が必要)
```

### 2. Windows イメージを入手
```bash
# UUP dump から作る(Microsoft の更新サーバーから取得。時間がかかる)
python3 -I tools/l4t-setup/w4t_getwim.py --uup 23H2 --language ja-jp --out ~/w4t-windows
# 手元に ARM64 の ISO がある場合
python3 -I tools/l4t-setup/w4t_getwim.py --iso ~/Win11_arm64.iso --out ~/w4t-windows
```

### 3. UEFI(`bl33.bin`)を入手
GitHub の `winx-test` ブランチの Actions「build-bl33」から、成果物 `bl33-erista` をブラウザでダウンロードして展開します（GitHub へのログインが必要）。

### 4. インストール
```bash
lsblk -o NAME,SIZE,FSTYPE,LABEL,MOUNTPOINT      # パーティション名を確認し、対象はアンマウント
wimlib-imagex info ~/w4t-windows/install.wim     # Index を確認(ESD なら install.esd)
sudo mount /dev/mmcblk0p1 /mnt                   # hekate の FAT32

sudo python3 -I tools/l4t-setup/w4t_winsetup.py --wim ~/w4t-windows/install.wim --index 1 \
    --windows /dev/mmcblk0p3 --esp /dev/mmcblk0p2 --drivers build/HAC-001 --set-active \
    --hekate /mnt --bl33 ~/bl33.bin \
    --fwfetch ~/.cache/w4t-fwfetch/release/fwfetch --fw-search /mnt --fw-search / --fw-download \
    --check
```
デバイス名と Index は例です。`--check` の表示が正しければ、`--check` を外して実行します。確認のためにパーティション名の入力を求めます。終わったら hekate の「Windows (SwitchWOA)」を選びます。

`--hekate` は `switchroot/switchwoa/` に `bl31.bin` と `bl33.bin` を置き、`hekate_ipl.ini` に項目を足します（元のファイルは `*.w4t-bak`）。`bl31.bin` は、指定が無ければ自分の L4T の `switchroot/ubuntu/bl31.bin` を使います。

| オプション | 内容 |
|---|---|
| `--set-active` | 起動パーティションの MBR アクティブフラグを立てる（無いと Windows 内の `bcdedit` が失敗する） |
| `--skip-driver Switch-Gpu` | 指定したドライバーのフォルダーを入れない（繰り返し指定可） |
| `--locale en-US` | BCD とブートの言語（既定 `ja-JP`） |
| `--no-winx-layout` | `switchroot\winx\windows` 側を作らない |
| `--bl31 FILE` | `bl31.bin` を指定する |
| `--fw-download` | 見つからないファームウェアを公式の配布元から取得する（NVIDIA のパッケージは約 1 GB） |

## 注意
- L4T Ubuntu と Windows を同じ SD に置くと片方が壊れた事例があります。L4T は導入作業にだけ使い、バックアップを残してください。
- ファームウェアは `--fwfetch` を付けたときだけ入ります。`MISS` と出たものは見つかっていません。
- UUP dump からの取得と、L4T 上での実行は未確認です（作成した環境から UUP dump に接続できませんでした）。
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
sudo apt install wimtools ntfs-3g python3-hivex python3-venv fdisk dosfstools genisoimage p7zip-full
python3 -m venv --system-site-packages /tmp/venv && /tmp/venv/bin/pip install pytest
sudo /tmp/venv/bin/python -m pytest tools/l4t-setup/tests
```

## 出どころ
- BCD の構成: `drivers/t214-aula/upstream-src/desktop/`（DanilKhmyrov/windows-switch、GPL-2.0）
- オフラインのブートドライバー登録: virt-v2v（`libguestfs-common` の `inject_virtio_win.ml`）のキー配置を参考に書き直し
- 手順の順番: `winx-test` ブランチの `Winx-Install.cmd`
