# Rescue（WinPE）のセットアップ手順

作成 2026-11-29 ／ 対象: winx ブランチの Make-RescueBoot.ps1、Build-WinxPE.ps1 -Rescue、test ブランチの SwitchPatcher

**状態: 実機で動かしていない。** この文書を書いた場所には Windows も bcdedit も Switch も無く、スクリプトは一度も実行していない。BCD の作り方は、ruje の Lite WinPE の記録（reference/ruje-0504-2/winx/docs/hdh001-lab と hdh001-winarm-r3）にある手順に合わせた。「確認済み」はソースと記録を読んで確かめたこと、「未確認」は実機が要ること。

## 0. 全体の順番

| 手順 | 何をする | 使うもの |
| --- | --- | --- |
| A | Rescue 用の WinPE（boot.wim）を作る | Build-WinxPE.ps1 -Rescue（-DataDrive は付けない） |
| B | カードの FAT32 側に、起動ファイル・専用 BCD・rescue.sdi・rescue.wim・bl31/bl33・目印・SHA-256 の一覧を置く | Make-RescueBoot.ps1 |
| C | hekate のメニューに「Rescue (WinPE)」を足す | SwitchPatcher、または手で hekate_ipl.ini |
| D | 機種ごとに実機で確かめる | §5 のチェックリスト |

A と B は PC（Windows）で行う。管理者の PowerShell が要る。

## 1. 要るもの

- Windows PC（ARM64 でも x64 でもよい。bcdedit が動けばよい）
- Windows ADK と、その WinPE アドオン。**ARM64 の WinPE は Windows 10、または Windows 11 の 22000 / 22621 / 22631 を使う。** 24H2 以降は Switch の CPU（Cortex-A57、ARMv8.0）で起動しない（Build-WinxPE.ps1 の説明どおり）
- SD ホストのドライバ（署名済みのパッケージ）。**これが無いと WinPE が起動しても SD が見えず、ログも残らない。** Lite は ruje の Stage6Kit の nvtsdhc 系。Erista は nvtsdhc（README では未実機）
- カード（FAT32 側が hekate の領域）。カードのバックアップ
- bl31.bin と bl33.bin（§3 の B で、今動いているものをコピーするか、ファイルを指定する）

## 2. 手順 A: Rescue の WinPE を作る

```powershell
cd <winx ブランチ>\extras\winpe\installer
.\Build-WinxPE.ps1 -OutDir C:\WinPE_arm64_rescue -Rescue -Drivers D:\Stage6Kit\nvtsdhc
```

- OutDir は新しいフォルダ（既にあると止まる）。
- 終わると `C:\WinPE_arm64_rescue\media\sources\boot.wim` ができる。これが rescue.wim になる。
- テスト署名のドライバなら、証明書の投入が要る（tools/testsign、add-cert-offline.ps1。ruje の記録では WinPE の Root と TrustedPublisher に公開証明書を入れている）。
- **-DataDrive は付けない。** 付けると、BCD などがまだ無い状態で SHA-256 の一覧が作られ、不完全になる。

## 3. 手順 B: カードに起動ファイルを置く

カードを PC に挿す（FAT32 側が F: とする）。

```powershell
.\Make-RescueBoot.ps1 -DataDrive F: -Media C:\WinPE_arm64_rescue\media -UseCurrentBl31Bl33
```

bl31 / bl33 を自分で指定するなら、`-UseCurrentBl31Bl33` の代わりに `-Bl31 <パス> -Bl33 <パス>`。

### 何が作られるか

| 場所（カードのルートから） | 中身 |
| --- | --- |
| EFI\SwitchRescue\bootmgfw.efi と、フォント・リソース | ADK のメディアから。EFI\Microsoft と EFI\Boot には**触らない** |
| EFI\SwitchRescue\BCD | ADK メディアの BCD を写して、下の 4 つを設定したもの |
| boot\rescue.sdi | ADK の boot.sdi を、名前を変えて写したもの。boot\boot.sdi には触らない |
| sources\rescue.wim | media\sources\boot.wim の写し |
| switchroot\switchwoa-rescue\ | bl31.bin、bl33.bin、MEDIA.ID（内容は `SWITCH-RESCUE-R1` と改行） |
| SwitchRescue\ | RESCUE.ID、Rescue-Menu.cmd、MANIFEST.sha256、BCD-REPORT.txt |
| winx-install\logs, backup, checkpoints | 空のフォルダ（Rescue が診断を書く先） |

### BCD に設定される内容

ruje の Lite WinPE と同じ作りにしている（専用の BCD を、boot manager と同じ専用フォルダに置く）。

1. `device` と `osdevice` を `ramdisk=[boot]\sources\rescue.wim,{ramdiskoptions}` にする
2. `{ramdiskoptions}` の `ramdisksdidevice` を `boot`、`ramdisksdipath` を `\boot\rescue.sdi` にする
3. `testsigning` を `on` にする（テスト署名の SD ドライバを読むため。署名済みだけなら `-NoTestSigning`）
4. 表示名を `Switch Rescue (WinPE)` にする

`[boot]` は「boot manager の置いてあるボリューム」を指す。カードの FAT32 側なので、sources と boot がそこにあればよい。実行後は **SwitchRescue\BCD-REPORT.txt を目で読む**（device・osdevice・ramdisksdipath・testsigning・loader が `\windows\system32\boot\winload.efi`）。スクリプトも同じ点を調べ、違えば警告を出す。

### 注意

- **MANIFEST.sha256 ができたら、その Rescue は凍結。** 2 回目の実行は止まる。やり直すときは、凍結を外す作業（昇格）として、手で SwitchRescue\MANIFEST.sha256 を消し、中身を確認してから行う。
- 今動いている bl33 をコピーした場合は通常のビルドなので、電源投入のあと**メニューが出る**。そこで「Rescue (WinPE)」を選ぶ（winx ブランチの bl33 には、EFI\SwitchRescue\bootmgfw.efi を自動で項目にするパッチが入っている）。メニュー無しで直行させるには §6。
- 凍結した bl33 が winx ブランチより古いと、自動検出に Rescue が無い。その場合は §4 の (c) で bootloader\res\winx\entries.ini に 1 行足す。

## 4. 手順 C: hekate の項目を作る

hekate のメニューの項目は、`hekate_ipl.ini` の「`[名前]` と、その下のキー」でできている。Rescue はこの 3 行。

```ini
[Rescue (WinPE)]
l4t=1
boot_prefixes=switchroot/switchwoa-rescue/
id=SWOARSC
```

| キー | 意味 |
| --- | --- |
| `[Rescue (WinPE)]` | メニューに出る名前 |
| `l4t=1` | Linux for Tegra の起動経路を使う。bl31.bin と bl33.bin を読んで UEFI を起動する。sc7entry.bin、sc7exit.bin、bpmpfw.bin は bootloader\sys\l4t にあるものが使われる（通常の Windows 項目と共通） |
| `boot_prefixes` | bl31.bin と bl33.bin のあるフォルダ。**末尾の `/` が要る** |
| `id` | 再起動先の指定に使う名前。**7 文字以内**（SWOARSC は 7 文字） |

通常の Windows の項目（SWOAHKT）と**フォルダだけが違う**。

### (a) SwitchPatcher で足す（test ブランチの Hekate.cs）

SwitchPatcher の hekate の手順を実行すると、ESP の switchroot\switchwoa-rescue に **bl31.bin と bl33.bin が両方あるときだけ**、上の項目を hekate_ipl.ini の末尾に足す。元のファイルは `hekate_ipl.ini.bak-<日時>-rsc` に残る。同じ項目が既にあれば何もしない。switchwoa-rescue の中身は**書かない、消さない**。順番は、**手順 B のあとに** SwitchPatcher を実行すること。

### (b) 手で足す

1. カードの FAT32 側を PC で開く。
2. bootloader\hekate_ipl.ini を、UTF-8 を保てるエディタで開く（メモ帳でもよい）。**改行は CRLF のまま。**
3. 末尾に空行を 1 つ入れて、上の 4 行を貼る。保存する。
4. Switch を hekate で起動し、メニューの「Launch」に **Rescue (WinPE)** が出ることを確認する。

hekate_ipl.ini に触りたくないときは、別のファイル bootloader\ini\switchwoa-rescue.ini に同じ 4 行を書いてもよい（hekate は bootloader\ini\ のファイルを「More configs」に出す。ruje の Lite の記録もこの置き方）。この場合、メニューの場所は「More configs」になる。

### (c) bl33 のメニューに足す（hekate を経由しない補助）

bl33 は、bootloader\res\winx\entries.ini の 1 行 1 項目（`名前|カテゴリ|パス.efi`）を読む。カテゴリは windows linux android other。

```
Rescue (WinPE)|other|\EFI\SwitchRescue\bootmgfw.efi
```

ファイルが無い項目は出ない。最大 64 件。

## 5. 手順 D: 実機で確かめる（機種ごと）

| 確認 | 期待 |
| --- | --- |
| hekate のメニューから Rescue (WinPE) を選ぶ | bl33 が起動し、WinPE が起動して cmd（または Rescue のメニュー）まで来る |
| Rescue のメニューの診断 | カードの winx-install\logs\<日時>\ にログができる |
| SD の書き込み | ログが書ける。電源を切って入れ直しても、書いた内容が読み戻せる（ruje の R3 は Lite 1 台でここまで通った記録） |
| 通常の Windows 項目 | Rescue を置く前と同じに起動する（EFI\Microsoft と switchwoa には触っていないはず） |

**Erista と OLED は未実証。** nvtsdhc は README に「未実機」、インストーラーの文書に「Windows のロゴで止まる」とある。cmd まで来ない機種では、Rescue は役に立たない。先にここを通す。

うまく行かないとき、画面に出る文言で段階が分かる。

- 「Rescue marker ... not found」: switchroot\switchwoa-rescue\MEDIA.ID が読めない（直行ビルドの場合）
- WinPE のロゴで止まる: BCD の device / osdevice、rescue.sdi、rescue.wim の場所を BCD-REPORT.txt で確かめる
- WinPE は起動するが SD が見えない: -Drivers のドライバと、署名・testsigning

## 6. メニュー無しで直行するビルド（任意）

RescueSdBoot.c は、通常の bl33 のメニューの代わりに、Rescue を直接起動する bl33 用のソース（`PlatformBootManagerAfterConsole` を持つ）。**PlatformBootManagerLib.inf にも build.sh にも組み込んでいない。** 組み込むなら、Rescue 専用のビルドで、.inf の `[Sources]` の `LiteHomeBoot.c` を `RescueSdBoot.c` に差し替える（同じ関数を持つ別のファイルと衝突しないか、ビルドで確かめる。未確認）。作った bl33 は、実機で通ったあとに、SHA-256 つきで switchroot\switchwoa-rescue\bl33.bin に凍結する。Erista で `BeginWinPeGptView ()` が使えるかは分かっていない。

## 7. まだ作っていないもの

- メニュー 7（ドライバの削除）と 9（再起動先の指定）。9 には WinPE に SwitchPowerButton を入れる作業が要る
- 凍結した Rescue の入れ替え（昇格）の手順
- 実機での確認（§5）。この文書の手順は、どれも実機では動かしていない
