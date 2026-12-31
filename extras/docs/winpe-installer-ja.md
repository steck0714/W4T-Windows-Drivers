# WinPE 手動インストーラー（WinX）

WinPE（ARM64）の中で、Windows を SD に入れる作業を **1 手順ずつ手動で** 行うための道具です。Stage 6 の手順（イメージ展開 → 証明書 → ドライバー → 起動サービス → BCDBoot → テスト署名）を、メニューの項目にしました。どの項目も単独で、何度でも実行できます。

> **状態:** Windows でも WinPE でも実機でも、まだ一度も実行していません。この環境でできたのは、ラベルの参照・括弧の対応・改行コード（CRLF）・ASCII のみの機械チェックだけです。最初は必ず SD の丸ごとバックアップを取り、`CONFIRM=1`（既定）のまま、1 項目ずつ試してください。

## 入っているもの

| ファイル | 役目 |
|---|---|
| `winpe/installer/Winx-Install.cmd` | 本体。WinPE 上で動くメニュー |
| `winpe/installer/startnet-install.cmd` | `boot.wim` の `System32\startnet.cmd` にする。SD の目印ファイルを探してメニューを起動する |
| `winpe/installer/winx-install.sample.ini` | 設定の見本（`winx-install.ini` として SD に置く） |
| `winpe/installer/Build-WinxPE.ps1` | PC 側で WinPE（ARM64）を作る。ADK が要る |
| `winpe/installer/.gitattributes` | `.cmd` を CRLF のまま保つ（LF だと `goto` / `call` のラベルが外れることがある） |
| `winpe/startnet.cmd`（既存・変更なし） | 従来の USB 診断。`startnet-usbtest.cmd` として WIM にも入る |

画面の文字は英数字だけです。標準の WinPE のコンソールは日本語を表示できないためです。

## 用意するもの

- ARM64 の Windows イメージ（`install.wim` か `install.esd`）。**22000 / 22621 / 22631 を使ってください。** 24H2（26100）以降は Cortex-A57（ARMv8.0）では LSE のエミュレーション（lift81 など）が無いと起動しません。メニューは 26100 以上を見つけると警告します。
- ARM64 用の ADK と WinPE アドオン（Windows 10 ARM64、または古い Windows 11 のもの）。
- ドライバーのキット（署名済み）と、その公開証明書（`.cer`）。
- 空にしてよい Windows 用の NTFS 区画（Lite では `WINARM`）。

## 手順 1: WinPE を作る

PC の管理者 PowerShell で:

```powershell
.\winpe\installer\Build-WinxPE.ps1 -OutDir C:\WinPE_arm64_winx -Drivers D:\Stage6Kit\nvtsdhc -DataDrive F:
```

- `-Drivers`: WinPE に最初から入れるドライバー（SD を読む `nvtsdhc` など）。テスト署名で `.cat` が無いときだけ `-ForceUnsigned`。
- `-DataDrive F:`: SD の `F:\WINX_INSTALL_HERE.txt`（目印）と `F:\winx-install\winx-install.ini` を作る。
- `-IsoPath` / `-MediaDrive` は任意です。Switch では、WinX の起動経路（`EFI/LiteNV/` の RAM ディスク BCD と `sources\*.wim`、[lab 手順](hdh001-lab/README.md)）が WIM を読むので、**`C:\WinPE_arm64_winx\media\sources\boot.wim` を、その BCD が指す場所に置いてください。**

手でやる場合は、`copype arm64` → `boot.wim` をマウント → `startnet-install.cmd` を `Windows\System32\startnet.cmd` に、`Winx-Install.cmd` を `Windows\System32\winx\` にコピー → アンマウント（`/Commit`）です。

## 手順 2: SD に置くもの

```text
<SD のボリューム>\
  WINX_INSTALL_HERE.txt        空のファイル（目印）
  winx-install\
    winx-install.ini           設定（任意）
    Winx-Install.cmd           任意。置くと WIM 内のものより優先される
    install.wim / install.esd  任意。IMAGE= で別の場所も指せる
    Stage6Kit\                 署名済みドライバー一式 と Install-Lite*.cmd
    Stage6-Test.cer            公開証明書
```

4 GiB を超える WIM は FAT32 に置けません。NTFS か exFAT のボリュームに置き、`IMAGE=` で指定してください。

## 手順 3: WinPE で使う

起動すると `startnet-install.cmd` が目印を探してメニューを開きます。キーボード（USB）が使えないときは、`winx-install.ini` に値を入れて `AUTO=1` にすると、5 → 9 → A を自動で順に実行します。

| 項目 | 内容 |
|---|---|
| 1 | ディスク / ボリューム / 問題のあるデバイスの一覧 |
| 2 | ドライブ文字の無いボリュームに文字を割り当てる（diskpart） |
| 3 | 書き込み先（ターゲット）と、起動ファイルの置き先を決める |
| 4 | ターゲットの中身を空にする。**NTFS のシリアルは変わらない** |
| 5 | イメージを選び、ARM64 の版だけを `dism /Apply-Image` で展開する |
| 6 | 公開証明書を、オフラインの Windows の `Root` / `TrustedPublisher` に入れる |
| 7 | `dism /Add-Driver`。キットに `Install-LiteSystem.cmd` があれば Stage 6 の順で入れる |
| 8 | オフラインの SYSTEM ハイブで、`nvtsdhc` `sdbus` `sdstor` を `Start=0` にする |
| 9 | `bcdboot /f UEFI`、`testsigning on`。必要なら `bootaa64.efi` にローダーを置く |
| A | 検証（必須ファイル、BCD、ハイブの読み込み残り）。PASS / FAIL |
| R | 5 → 9 → A を順に実行。失敗した項目で止まる |
| F | フォーマット（`ALLOW_FORMAT=1` のときだけ） |
| S | ログを目印のボリュームの `winx-install.log` に保存 |

ログは `X:\winx-logs\winx-install.log` にあり、`S` か終了時に SD にコピーされます。

### 設定（`winx-install.ini`）の要点

- `TARGET` は空のままが安全です。WinPE ごとにドライブ文字が変わるので、項目 3 で毎回選びます（W4T の fwfetch と同じ考え方）。
- `BOOT_VOL` が空なら、起動ファイルはターゲット自身に作ります。Lite の Stage 6 は、読み取り専用 NTFS の UEFI ドライバーが `WINARM` の `\EFI\Microsoft\Boot\bootmgfw.efi` を読むのでこれです。
- Erista / hayato41200 方式（FAT32 の ESP に `EFI\Boot\bootaa64.efi` を置き、そこから `bootmgfw.efi` を起動）では、`BOOT_VOL` に ESP の文字、`SD_LOADER` に `kits\Switch-Sd\SDLOADAA64-NOCID.EFI`（Windows 11）を指定します。`DRIVER_MODE=recurse` で、HAC-001 のキットのフォルダーを `KIT` に指します。この経路の実機確認は、この道具ではできていません。
- winx の配置: `winx-install.ini` に `BOOT_PREFIX=switchroot\winx\windows` を書くと、bcdboot のあとに `EFI\Microsoft\Boot`（bootmgfw.efi と BCD）を `<BOOT_VOL>\switchroot\winx\windows\EFI\Microsoft\Boot` へコピーし、`SD_LOADER` を `<BOOT_VOL>\switchroot\winx\windows\EFI\BOOT\BOOTAA64.EFI` に置きます（UEFI は `...\EFI\BOOTAA64.EFI` も検出します）。コピーのみで、従来の `\EFI\Microsoft\Boot` は消しません。UEFI の起動メニュー（`SwitchBootEntries.c`）と Lite の直接起動（`LiteHomeBoot.c`）は、この配置を先に探します。実機未確認。
- 全項目は `winx-install.sample.ini` のコメントにあります。

### 回復メニュー (WinRE)

手順 7 のあとにメニュー `W` を実行すると (`R` なら自動)、`Windows\System32\Recovery\Winre.wim` に SD・入力・ファンのドライバと証明書を入れます。元のファイルは `Winre.wim.winx-bak` に残ります。画面・音・ネットワークのドライバは入れません。
手順 9 は `{bootloadersettings}` にもテスト署名を設定します。あとで Windows が作る回復用の起動項目は、この設定を引き継ぐ想定です。
実機と WinPE での実行は未確認です。失敗したときは `winx-install.ini` に `WINRE=0` を指定すると、この手順を飛ばせます。

## メニューを使わず、全部手打ちする場合

`W:` を空の Windows 区画、`D:` をイメージ、`K:\Stage6Kit` をキットとして、Stage 6 のコマンドをそのまま打てます（文字は環境に合わせて替える）。

```bat
dism /Get-WimInfo /WimFile:D:\sources\install.wim
dism /Apply-Image /ImageFile:D:\sources\install.wim /Index:N /ApplyDir:W:\

set "thumbprint=99C510FC6160C2294603EAD48DA8831210BBC56D"
certutil -addstore -f Root K:\Stage6Kit\Stage6-Test.cer
certutil -addstore -f TrustedPublisher K:\Stage6Kit\Stage6-Test.cer
reg load HKLM\Stage6Software W:\Windows\System32\config\SOFTWARE
reg copy "HKLM\SOFTWARE\Microsoft\SystemCertificates\Root\Certificates\%thumbprint%" "HKLM\Stage6Software\Microsoft\SystemCertificates\Root\Certificates\%thumbprint%" /s /f
reg copy "HKLM\SOFTWARE\Microsoft\SystemCertificates\TrustedPublisher\Certificates\%thumbprint%" "HKLM\Stage6Software\Microsoft\SystemCertificates\TrustedPublisher\Certificates\%thumbprint%" /s /f
reg unload HKLM\Stage6Software

cd /d K:\Stage6Kit
dism /Image:W:\ /Add-Driver /Driver:nvtsdhc\nvtsdhc.inf
call Install-LiteTouch.cmd offline W:\
call Install-LiteSystem.cmd offline W:\

reg load HKLM\Stage6System W:\Windows\System32\config\SYSTEM
reg query HKLM\Stage6System\Select
reg add HKLM\Stage6System\ControlSet001\Services\nvtsdhc /v Start /t REG_DWORD /d 0 /f
reg add HKLM\Stage6System\ControlSet001\Services\sdbus /v Start /t REG_DWORD /d 0 /f
reg add HKLM\Stage6System\ControlSet001\Services\sdstor /v Start /t REG_DWORD /d 0 /f
reg unload HKLM\Stage6System

bcdboot W:\Windows /s W: /f UEFI
bcdedit /store W:\EFI\Microsoft\Boot\BCD /set {default} testsigning on
bcdedit /store W:\EFI\Microsoft\Boot\BCD /enum {default}
```

`Select` が `1` 以外を指すときは、`ControlSet001` をその番号に替えます（メニューの項目 8 は自動で読みます）。

## 安全のための決まり

SwitchPatcher の設計（`Design-SwitchPatcher-ja.md`）の決まりを、WinPE 用にしました。

- `X:` と WinPE のシステムドライブには書かない。
- ターゲットのラベルが `TARGET_LABEL`（既定 `WINARM`）と違うと、確認する。
- 展開は、ターゲットが空のときだけ。すでに `Windows` があれば、**上書きはしない**（上書きは更新ではない）。
- 空にする・フォーマットするときは、`yes` と **ドライブ文字をもう一度** 入力する。
- 既存の `BCD` と `bootaa64.efi` は、`*.winx-bak` に 1 回だけ退避してから書く。
- オフラインのハイブは、失敗しても必ず `reg unload` する。外せないときは警告する（WinPE を再起動してから使う）。
- フォーマットは既定で無効。**NTFS のシリアルが変わり、`configure-target.py` で作ったカード専用の BL33 / nvtsdhc と合わなくなる** ためです。

## できないこと・未確認

- **実機での動作は未確認。** 2026-10-19 の時点で、WinPE は Windows のロゴまで進んで止まっています。この道具は WinPE のコマンドプロンプトが使えることが前提で、その停止は直しません。
- パーティションの作成はしません（Stage 6 の生成器は、カードを再分割しない前提です）。
- 分割 WIM（`.swm`）は未対応。
- `certutil` が無い WinPE では、証明書の項目は手順を表示して止まります（`certmgr.exe` を使う方法は Stage 6 の手順にあります）。
- 項目 8 は、サービスのキーが **すでにあるものだけ** を変えます。無ければ飛ばします（`FORCE_SERVICE_KEYS=1` で Stage 6 と同じく作る）。`dism /Add-Driver` がブート用のサービスキーを作るかは、実機で確かめてください。
- ログの `dism /English` や `pnputil` のオプションは、22000 以降の WinPE を想定しています。

## 出どころ

- Stage 6 の順序・コマンド: `steck0714/Winx` と `ruje0504-2/winx` の `docs/hdh001-home/README.md`、`Install-LiteSystem.cmd`
- 目印ファイルと rescan の待ちループ: 同 `docs/hdh001-lab/startnet.cmd`、`winpe/startnet.cmd`（`WINPE_LOG_HERE.txt`）
- 安全の決まり・BCD のバックアップ・`bootaa64.efi` のローダー: `hayato41200/Windows-for-Switch-Drivers` の SwitchPatcher、`kits/Switch-Sd`
- ドライブ文字を固定しない方針・BCD のテスト署名: `steck0714/W4T-Windows-Drivers`（`test`）の `PROGRESS.md`、`Set-SwitchTestSigning.ps1`

### BOOT_PREFIX を使うときの注意
- **BCD は2か所になります。** bcdedit や Windows 更新が書き換えるのは `\EFI\Microsoft\Boot\BCD` です。`Sync-SwitchrootBcd.cmd`（引数なしなら、`<prefix>\EFI\Microsoft\Boot\BCD` があるドライブを自動で探します。`Sync-SwitchrootBcd.cmd E: switchroot\winx\windows` のように指定も可）で、古いコピーを `BCD.sync-bak.N` に退避してから最新の BCD を `{bootmgr}` のパス付きで上書きします。Rescue-Menu の「デバッグオプション」と「BCD 復元」は両方のコピーを更新します。
- **「BCD は bootmgfw.efi と同じフォルダーにあれば読まれる」は未確認です。** 根拠は Rescue（`EFI\SwitchRescue\BCD`）の設計だけです。起動しない場合は、`\EFI\Microsoft\Boot` の従来の配置が残してあるので、そちらに戻して試してください。
- **SD ローダー（SDLOADAA64*.EFI）が探す bootmgfw.efi は固定です。** 実物のバイナリの文字列から、`\EFI\BOOT\WIN10AA64.EFI`、`\EFI\Microsoft\Boot\bootmgfw.efi`、`\bootmgfw.efi` を確認しました（hayato41200/Windows-for-Switch-Drivers の kits/Switch-Sd）。新パスは探しません。SD ローダー経由で起動するなら、従来の `\EFI\Microsoft\Boot` を消さないでください。新パスのコピーは、UEFI メニューの「Windows (winx bootmgr)」から直接起動するときに使います。
- **フォルダー名の大文字小文字。** FAT では区別されませんが、NTFS を EfiFs で読む構成では区別される可能性があります。インストーラは `BOOTAA64.EFI` と大文字で書きます。`BOOT_PREFIX` は実際のフォルダー名と同じ綴りで書いてください。
- **コピー対象。** `EFI\Microsoft\Boot` を丸ごとコピーしますが、`.winx-bak*` のバックアップは除外します。
