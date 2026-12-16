# L4tIniFix.efi

SD カードを区画し直したあと、hekate の L4T 用 ini にある `rootdev=mmcblk0pN` が古い番号のまま、というときに直す EFI アプリです。
**実機（Switch）ではまだ動かしていません。** 確認したのは QEMU（AArch64 virt + EDK2）上だけです。

## 何をするか
1. `\bootloader\hekate_ipl.ini` と `\bootloader\ini\*.ini` を読む。
2. `l4t=1`・`id=<ラベル>`・`rootdev=mmcblk0pN` がある項目だけを対象にする（`emmc=1` の項目と、`rootdev=sda1` など SD 以外は触らない）。
3. 同じ SD 上の ext2/3/4 のうちラベルが `id=` と同じものを探し、その Linux 上の区画番号（GPT は項目の番号、MBR は主区画 1〜4、論理区画は 5 以降）を求める。
4. 番号が違えば、`mmcblk0p` の後ろの数字**だけ**を書き換える。改行コードや他の行はそのまま。
5. 書き換える前に、キー入力（Y か Enter）を待つ。ほかのキーなら何もしない。元のファイルは初回だけ `<名前>.bak` に残す（すでにあれば上書きしない）。書いたあと読み直して一致を確かめる。

ラベルに合う ext4 が無い、または 2 つ以上ある、`rootdev=` が 1 項目に複数ある、のどれかなら、その項目は触らずに理由を表示します。Android の項目（`id=SWANDR`）は ext4 のラベルに合うものが無いので触りません。

## 根拠（switchroot 公式 wiki の記述）
- `id=SWR-UBU` は Linux 区画のファイルシステムラベルで、`rootdev` が無ければ initramfs がこのラベルから区画を探す。つまり **`rootdev=` を書いていない ini は番号がずれても直す必要がない**。
- `rootdev=mmcblk0p2` を書いてあるときだけ、区画番号がずれると壊れる。
- ini のコメントに `#` は使えず `;` を使う、キーの間に空行を入れない、という注意書きがある。このアプリは `;` と `#` で始まる行をキーとして読まない。

`rootdev=` があっても initramfs が `id=` で探し直すかどうかは、公式の説明（`auto_rootdev_disable` で「id による rootdev 検索を止める」）から読み取れるだけで、initramfs のソースでは確認していません。

## ビルドとテスト
```
bash clean/l4t-inifix/build.sh <edk2 の checkout（MdePkg/Include があればよい）> out
python3 clean/l4t-inifix/test_host.py                  # core のテスト。正解は sfdisk の番号
python3 clean/l4t-inifix/test_qemu.py out/L4tIniFix.efi   # 実イメージで UEFI Shell から実行
```
必要: clang, lld, qemu-system-arm, qemu-efi-aarch64, efi-shell-aa64, mtools, dosfstools, e2fsprogs, fdisk, gdisk, python3-pexpect。
EDK2 は MdePkg のヘッダだけを使い、ライブラリはリンクしません（`memcpy` などは自前）。

QEMU のテストでは次を確認しています: MBR（ext4 が 4 番）、GPT（エントリ 6 番、2〜5 は空）、論理区画（5 番）、確認キーを押さない、ラベルが合わない、同じラベルが 2 つ、すでに正しい、`\bootloader` を持つ FAT が 2 つ、番号の桁が減る、SD が満杯でバックアップを書けない、2 回実行しても 2 回目は何もしない・バックアップは最初のまま。どのケースでも `android.ini` と `hekate_ipl.ini` は変わりません。

## 実機でまだ確認していないこと
- bl33 の起動メニューからの起動と、ボタンでの Y/Enter 入力。メニュー項目は `patches/0028` で入っています（「L4T ini fix」。SD の `\switchroot\winx\tools\L4tIniFix.efi` に置くと使う想定）。
- Switch の SD コントローラ越しの BlockIo / FAT 書き込み。
- hekate が `.bak` を読み飛ばすこと（`.ini` で終わるファイルだけ読む想定で、名前を `.ini.bak` にしています）。

## 既知の制限
- 対象は、`\bootloader` を持つ最初の FAT 区画だけです(SD は 1 枚の想定)。解析も書き込みもその区画に対して行い、ほかの FAT 区画は触りません(QEMU テスト `two_fats`)。
- 実機に載せたバイナリは、CI(`l4t-inifix` ワークフロー)の成果物 `L4tIniFix.efi` と `.sha256` を使ってください。リポジトリには `.efi` を入れていません。

