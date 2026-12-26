# winx-bl33-builder

Nintendo Switch (Erista 優先) 用 `bl33.bin` を **edk2-stable202611** で 0 から作るビルダー。
steck0714/winx を土台に、hayato41200 / ruje0504-2 を参照リポジトリとして毎回取得する。

## 使い方
    sudo apt-get install -y git python3 python3-venv build-essential uuid-dev gcc-aarch64-linux-gnu acpica-tools
    ./build.sh            # EfiFs(NTFS/exFAT/ext4/XFS/Btrfs/F2FS/EroFS)入り
    ./build.sh --no-fsdrv # FAT のみ
結果: `out/bl33.bin`, `out/bl33.bin.sha256`, `out/sources.txt`(取得コミット), `out/build.log`

## 方針
- 毎回リポジトリ内の `work/` と `out/` を作り直して全部取り直す。キャッシュ・「あればスキップ」分岐なし。取得/パッチ/移行ルールの失敗は即停止。削除前にパスを固定値と照合し、シンボリックリンクなら停止する。
- steck0714 のツリーは 202402 風の DSC と新しい FDF が混在 → `tools/migrate_edk2_202611.py` が規則ごとに変換し、
  空振り（0件変更）はエラー。`tools/check_refs.py` が INF 参照の存在を検査。
- EfiFs v1.13 と GRUB / gnu-efi はコミット固定＋照合。
- `make-bl33.py --verify`、XUSB ファーム GUID 非混入チェック、SHA256 出力。

## Erista から Windows を起動する場合

- 既定ビルドは `SWITCH_ACPI_SD_NVTSDHC=1` を有効にし、DSDT に Windows 用 SD ホストを記述する。Windows起動中にブートSDを抜かない前提で、SDホストとカードスロット子デバイスの `_RMV` をともに `Zero` にし、Windowsに固定デバイスとして扱わせる。これによりページファイルの保存先候補になることを狙う。Erista の SDMMC 初期化は `patches/0004-sdmmc-erista-support.patch` が担当する。
- EDK2 stable202602 以降の `ArmGenericTimerGetTimerFreq()` は `CNTFRQ_EL0` を直接読み、stable202402 のように `PcdArmArchTimerFreqInHz` を使わない。移行時にT210/T210B01共通の19.2 MHzをタイマー頻度APIへ固定し、TimerDxe・RTC・SMBIOS・TimerLibで値が食い違わないようにする（CNTFRQ_EL0自体には書き込まない）。
- この構成では `SDLOADAA64*.EFI` を併用しない。SD ホスト ACPI が重複するため。`patches/0019-winx-switchroot-windows-bootaa64.patch` を含むビルドは、メニューに `\switchroot\winx\windows\EFI\BOOT\BOOTAA64.EFI` を候補として出す。ただし、そこから起動した場合にWinX側BCDが選ばれるかは未確認。確実にWinX側BCDを使う配置は、同じ `EFI\Microsoft\Boot` に `bootmgfw.efi` と `BCD` を置いて `Windows (winx bootmgr)` を選ぶ方法。
- `--woa` はTianoCore EDK2の汎用XhciDxe（NVIDIAのXHCIドライバソースではない）を `XhciDxeTegra.efi` としてステージし、XUSBの起動後にHCがRUN状態になるか確認する。成功すればXHCIを使い、失敗時はログを出してUSB1側の `EhciDxeTegra` を起動する。実機での切替確認は未実施。
- ACPI の固定扱い変更は静的な記述のみ確認済み。Windows上でC:の媒体種別やページファイル設定が変わるかは実機未確認。Windowsを完全にシャットダウンする前にSDカードを抜かないこと。
- 0019/0020 は現時点で全パッチ適用後のEDK2ビルドと実機起動が未確認。起動前に生成物の `sources.txt` とSHA-256を保存し、既存の `bl33.bin` をバックアップする。

## 追加した機能 (patches/0001-touch-screenshot-osdetect.patch)
1. タッチ操作中はマウスカーソルを出さない: タッチドライバが指を置くたびに MouseCursorDxe の `HideForTouch` を呼び、
   カーソルを消して、実マウスが動くか押されるまで再表示しない。デバイスパス判定は `IsDevicePathEnd` に修正。
   メニューは従来どおりタップで項目選択・実行。
2. スクリーンショット: 保存先を「リムーバブル媒体」優先→無ければ書込可能な任意の FAT ボリュームへフォールバック
   （SD が RemovableMedia=FALSE を返す場合に保存できなかった）。
3. OS 検出: entries.ini が無くても、全ボリュームの `\EFI\Microsoft\Boot\bootmgfw.efi`、`\EFI\BOOT\bootaa64.efi`、`\switchroot\winx\windows\EFI\BOOTAA64.EFI`、`\switchroot\winx\windows\EFI\BOOT\BOOTAA64.EFI`、
   Ubuntu/Fedora/GRUB 等を探して起動項目に追加（0バイト・ディレクトリは除外、既存項目と重複しない）。
4. ビルド修正: MouseCursorDxe に DevicePathLib、SidebandButtons.c のインクルード順。

## ruje の UEFI と hayato の部品（追加のみ。既定の動作は変えない）
- `./build.sh --ruje-uefi`: `NintendoSwitchPkg` を steck0714/winx 単体ではなく、ruje0504-2/winx（`hdh001-hekate-sd`）に steck を**マージ**したものにする。
  ruje は steck より先に進んでいる（B01 UsbPrepare、ボード判別、JoyCon/Aula/Iowa の ACPI、GPU 電源 ASL など）。steck 側は何も落とさない。マージが衝突したらビルドが止まる。
- `./build.sh --hayato-extras`: hayato41200/Windows-for-Switch の `SwitchTouchDxe`（タッチを EFI_ABSOLUTE_POINTER に）と `SwitchMenuApp`（メニューアプリ）を足す。
  パッケージに既にあるものは上書きしない。DSC/FDF には `!ifdef SWITCH_HAYATO_EXTRAS` で入るので、付けなければ何も変わらない（`tools/hayato_extras.py`）。
  steck 側の `TouchPanelDxe` は残るので、タッチの提供元が 2 つになる。実機でどちらを使うか決めてから既定にすること。
- 確認したこと: 両方付けた EDK2 フルビルド（edk2-stable202611、aarch64 gcc）が通り、`make-bl33.py --verify` も通った（静的検査のみ）。FV 使用率 92%（0xeb128 / 0xff000）で余裕は少ない。
  未確認: 実機、`--woa` との組み合わせ。`--no-fsdrv` では従来から `check_refs.py` が EfiFs の参照不足で止まる（今回の変更とは無関係）。

## Erista GPU ノード（`--erista-gpu`）
`./build.sh --erista-gpu`（Actions の手動実行では `erista_gpu`）で、DSDT に GPU0（`ACPI\SWOA0F02`、W4T の `TegraGpu` Erista 用）を足す。
`tools/erista-gpu/apply_gpu_patch.py` が `SwitchExtensions.asl` の CPUC の CAR 窓を 0x100 に狭め、PWRB の MAX77620 接続を Shared にして、GPU0 を入れる
（W4T `test` ブランチの `acpi/t210/icosa/` と同じ内容。`SWITCH_ERISTA_GPU` で囲んであるので付けなければ AML は変わらない）。割り込み（`SWITCH_ERISTA_GPU_IRQ`）は試験後まで付けない。
確認したこと: パッチ後の DSDT を iasl でコンパイルでき、フラグなしの AML は変更前と同一。確認していないこと: 実機、EDK2 のフルビルド。
`SWOA0E01`（SwitchDisplay）はこのビルダーの DSDT にまだ無い（hayato の DSDT にはある）。

## ビルドオプション一覧（2026-12-09 時点）
| オプション | 内容 | 状態 |
|---|---|---|
| (なし) | 2026-12-25 から Erista は `--woa` 相当（基板初期化を待ってから Windows を起動）、画面は横 (`--win-portrait` で縦)。ESP に `tegra21x_xusb_firmware` が無い場合は EHCI に切替（[詳細](CHANGES-20261225-handoff-ja.md)） | ビルド+静的検証。実機未確認 |
| `--ehci` | 以前の既定（EHCI のみ、XUSB ファーム不要）。初期化されない SWOA 機器は ACPI に出さない | ビルド+静的検証。実機未確認 |
| `--win-portrait` | Windows にパネル本来の縦 720x1280 の画面を渡す（横画面で不具合が出たときの切り戻し用） | 実機未確認 |
| `--no-handoff` | 切り分け用。hayato41200 のクロック/PMIC/PinMux 差し替えを入れない | 実機未確認 |
| `--no-fsdrv` | EfiFs を入れない（FAT のみ）。`check_refs.py` が EfiFs 参照不足で止まる既知の問題あり | — |
| `--woa` | TianoCore 由来の XhciDxeTegra を試し、動作しない場合はログを出して EhciDxeTegra に切替（XUSB ファームを ESP から読む）。`out/XhciDxeTegra.efi` も出力 | 実機未確認 |
| `--fast-init` | UsbPowerAudit の開始を 10 秒 → 0.5 秒、青画面抑止（`--woa` 必須、patch 0014/0015） | 実機未確認 |
| `--sd-fast` | SdMmc 50 MHz ハイスピード + 25 MHz への自動フォールバック。低速で読めた後、同じデータを高速で再検証できれば高速へ復帰。読み取り要求は最大256 KiB（patch 0016/0022/0023/0024） | 実機未確認 |
| `--erista-gpu` | T210/Icosa ボードプロファイルを選び、DSDT に `ACPI\SWOA0F02`（Erista GPU）を追加 | iasl のみ確認 |
| `--winx-rev=<40桁sha>` | steck0714/winx をそのコミットで取得（パッチ取り込み前の基点は `2a081e25012cacfa6194238d30c089770a7bebda`）。`--ruje-uefi` 系ではマージする側のコミット | 確認済み（既定・`--woa --erista-gpu`・`--winx-rev=2a081e2…` のビルドと静的検証） |
| `--lite` | Switch Lite(HDH-001 / T214)用。ruje0504-2/winx の Lite プロファイル(`SWITCH_LITE_*`)。`--ruje-uefi` を含む。`--lite-target=<winarm-target.h>`(自分のSDから `configure-target.py` で作る)か、確認用の `--lite-unbound` が必須。`--erista-*` `--joycon` `--woa` とは併用不可。NTFS-3G UEFI 1.9 を sha256 確認つきで取得 | `--lite-unbound` は静的検証のみ(`out/bl33.bin` と `out/DO-NOT-FLASH.txt`、どのSDにも合わず書き込み不可)。実機未確認 |
| `--ruje-uefi` | ruje0504-2/winx に steck をマージしたものを土台にする | 静的検証のみ |
| `--erista-dock` | 純正ドック表示（`--ruje-uefi --woa --erista-gpu` を含む） | 実機未確認 |
| `--erista-wifi` | 内蔵 Wi‑Fi 引き継ぎ（`--erista-dock` と併用可） | 実機未確認 |
| `--joycon` | Joy-Con ACPI（`--ruje-uefi --woa --erista-gpu` を含む、FAN_DUTY=76） | 実機未確認。入力ドライバ `WinXJoyConInput` は未実装 |
| `--hayato-extras` / `--hayato-touch` | hayato41200 の SwitchMenuApp / SwitchTouchDxe を追加 | 静的検証のみ |
| `--gpu-probe` | `out/GpuProbe.efi` を追加 | — |
| `--skip-patch=NNNN` | 指定番号のパッチを飛ばす（切り分け用） | — |

パッチは `patches/0001`〜`0018` を番号順に適用（steck0714/winx 最新に対し全件 `git apply` 成功を 2026-12-09 に確認）。
`0019`〜`0020` は switchroot レイアウト用（2026-12-11 追加。確認できたのは snapshot の `SwitchBootEntries.c` / `LiteHomeBoot.c` に当たることだけで、0001〜0018 を順に当てた状態での確認は未実施）。
`0025` は `--woa` 向けのTianoCore XHCI登録と、失敗時だけEHCIを起動するフォールバック。ビルドと実機確認はこれから。

## 未確認
実機での動作は未確認（ビルドと静的検証のみ）。SWITCH_EXCFB(FbExceptionHandlerLib)は 202611 未対応。

## TimerLib（`patches/0003-switch-arch-timerlib.patch`）
- edk2-stable202602 以降の `ArmArchTimerLib` は `CNTFRQ_EL0` を直接読む（202402 は `PcdArmArchTimerFreqInHz` を優先）。移行時に `ArmGenericTimerGetTimerFreq()` も19.2 MHzへ固定し、TimerDxe・RTC・SMBIOSを含む利用側を同じ値にそろえる。CNTFRQ_EL0へは書き込まない。
- `tools/timer-check` はCNTFRQ_EL0を診断表示し、経過時間換算にはプラットフォーム周波数を使う。レジスタ値とAPI値の差だけで失敗とはしない。
- 変更後のEDK2フルビルド、QEMU計測、実機計測は未実施。以前の27項目PASSは、ArmGenericTimerCounterLibを固定周波数にする前の結果なので、今回の変更の検証結果としては扱わない。

### tools/timer-check
`TimerCheck.efi`（TimerLib の検査とCNTFRQ_EL0 / CurrentELの診断表示）。最終行は `RESULT: PASS` または `RESULT: FAIL (n)`。CNTFRQ_EL0の不一致は診断情報で、何も書き込まず、リセットもしない。
- 仮想環境: `./build.sh` のあとで `tools/timer-check/run-qemu.sh`（要: `qemu-system-arm qemu-efi-aarch64 efi-shell-aa64 mtools dosfstools`）。`out/timer-check/` に FAT イメージ・両版の .efi・シリアルログが出る。
- 実機（未確認）: `out/timer-check/TimerCheck-switch.efi` を SD の FAT 側に置き、UEFI Shell から実行して周波数と遅延計測を確認する。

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

## クレジット / ライセンス
このビルダーは、下の先行プロジェクトの成果の上にある。各権利者の著作権と許諾条件を尊重すること。
抜けや誤りは Issue / PR で直してほしい。ライセンスの要約は `NOTICE.winx.md`（steck0714/winx、`snapshot/` には含めていない）と、
ブランチの `LICENSE`（GPL-2.0）・`CREDITS.md`（W4T の全クレジット）を参照。これは法的助言ではない。

### ビルドで取得・使う物
| 出典 | 権利者 | 使った部分 | ライセンス |
|---|---|---|---|
| [steck0714/winx](https://github.com/steck0714/winx) | steck0714 ほか | ビルドの土台（NintendoSwitchPkg の fork 一式、`Tools/make-bl33.py`、`Tools/Bl33/bl33_stub.S`、同梱の EfiFs v1.13 事前ビルド済みバイナリ） | GPL-2.0-only（ファイルごとの SPDX 表記に従う） |
| NintendoSwitchPkg（Ben (Bingxing) Wang / imbushuo、2019–2021） | Ben (Bingxing) Wang、各ポート作者 | UEFI プラットフォームパッケージの原作 | GPL-2.0、ファイルごとに GPL-2.0+ / BSD-2-Clause-Patent ほか |
| [ruje0504-2/winx](https://github.com/ruje0504-2/winx) | ruje0504-2 | 毎回取得する参照元。上流 winx の直近の修正・Lite 向け構成の出どころ | GPL-2.0 |
| [hayato41200/Windows-for-Switch](https://github.com/hayato41200/Windows-for-Switch) / [-Drivers](https://github.com/hayato41200/Windows-for-Switch-Drivers) | hayato41200 | 毎回取得する参照元。SWOA デバイス（DSDT）、UsbPowerAudit、SwitchPatcher の安全の決まり、`kits/Switch-Sd`（SDLOADAA64）の方式 | GPL-2.0 |
| [TianoCore EDK II](https://github.com/tianocore/edk2)（`edk2-stable202611`） | TianoCore、Intel ほか | ファームウェアのコア・ライブラリ・ビルド系 | BSD-2-Clause-Patent（一部は各ファイルに従う） |
| [pbatard/EfiFs](https://github.com/pbatard/efifs) v1.13（`0f1b63b9…`） | Pete Batard | NTFS / exFAT / ext4 / XFS / Btrfs / F2FS / EroFS などの読み取りドライバ | GPL-3.0-or-later |
| GRUB（`f10ad08f…`、[rhboot/grub2](https://github.com/rhboot/grub2) から取得） | GNU GRUB 開発者 | EfiFs が使うファイルシステムコード | GPL-3.0-or-later |
| [gnu-efi](https://github.com/ncroxon/gnu-efi)（`3cf072ac…`） | gnu-efi 開発者 | EfiFs のビルド依存 | ファイルごとに従う（BSD 系） |

### 技術の出どころ（コードまたは仕様）
| 出典 | 権利者 | 使った部分 | ライセンス |
|---|---|---|---|
| [CTCaer/hekate](https://github.com/CTCaer/hekate) | CTCaer、naehrwert、shchmue、Billy Laws ほか | bl33 の読み込み規約（`0xAA000000`、EL2t）、`Include/Device/T210.h` ほか Tegra210 のレジスタ・初期化の移植 | GPL-2.0-only |
| [Switchroot](https://switchroot.org) / L4T | Switchroot チーム、NVIDIA | BL31 と hekate → BL31 → bl33 のブート連鎖 | 各プロジェクトに従う |
| [DanilKhmyrov/windows-switch](https://github.com/DanilKhmyrov/windows-switch) | DanilKhmyrov | EL2 shim・UEFI パッチ方式の参考（winx 経由） | GPL-2.0 |
| [brunostjohn/ios-on-switch-lmao](https://github.com/brunostjohn/ios-on-switch-lmao) | brunostjohn | ハードウェア初期化の参考（winx 経由） | GPL-2.0 |
| Linux カーネル / coreboot | 各開発者 | bm92t36 の挙動、アドレスマップなど（コメント・仕様の参照のみ） | GPL-2.0 |

### WinPE 手動インストーラー（`extras/`）の出どころ
| 出典 | 使った部分 |
|---|---|
| steck0714/winx、ruje0504-2/winx の `docs/hdh001-home`（Stage 6、`Install-LiteSystem.cmd`） | 展開 → 証明書 → ドライバー → 起動サービス → BCDBoot → テスト署名の手順 |
| 同 `docs/hdh001-lab/startnet.cmd`、`winpe/startnet.cmd` | 目印ファイルと rescan の待ちループ |
| hayato41200/Windows-for-Switch-Drivers（SwitchPatcher、`kits/Switch-Sd`） | 安全の決まり、BCD のバックアップ、`bootaa64.efi` のローダー |
| steck0714/W4T-Windows-Drivers | ドライブ文字を固定しない方針、BCD のテスト署名（`Set-SwitchTestSigning.ps1`） |
| Microsoft Windows ADK / WinPE、DISM、BCDBoot | インストーラーが呼び出す道具（このリポジトリには含めない。Microsoft の許諾に従う） |

### このリポジトリで追加した物
`build.sh`、`tools/`、`patches/`（タッチ時カーソル非表示・スクリーンショット保存先フォールバック・OS 自動検出と WinPE 手動項目）、
`.github/workflows/`。パッチは GPL-2.0-only のツリーへの変更なので、同じ GPL-2.0-only とする（ブランチの `LICENSE`）。
AI（Claude）の支援を受けて作成した。

Nintendo、Nintendo Switch は任天堂の商標。このプロジェクトは任天堂とは無関係。

## --gpu-probe (read-only hardware probe)

`./build.sh --gpu-probe` also builds `out/GpuProbe.efi`. Run it from the UEFI shell / boot menu on the console: it prints (and saves to `\GpuProbe.txt`
on the volume it was started from) HIDREV, whether the MAX77621 GPU rail answers on I2C5 (Erista-style), PMC power-gate state of 3D/NVDEC/NVJPG,
the CAR clock/reset bits and source registers for NVDEC/NVJPG/Host1x, and a few PMIC registers. It only reads. Send the text back to
confirm the NVDEC/GPU assumptions in the W4T TegraGpu notes (cold power-up needed or not, rail present or not). Not hardware-tested by the author.

## StorageXfer.efi (pick files on external storage and copy / view them, in UEFI)

Every `./build.sh` also builds `out/StorageXfer.efi` (a stand-alone UEFI application, **not** in the firmware volume, so it costs no flash space).
Run it from the UEFI Shell (`fsN:\StorageXfer.efi`) or from any boot menu that can start an `.efi`. Source: `tools/storage-xfer/`.

* It lists every volume the firmware can see: the SD card, USB sticks and HDD/SSD in USB enclosures. The bundled EfiFs drivers (`SWITCH_FSDRV`, on by default)
  make NTFS / exFAT (Windows), ext2/3/4 / XFS / Btrfs (Linux) and F2FS / ext4 / EROFS (Android) readable.
  The volume list shows bus, file system, RW/RO, size, free space and label.
* Browse folders, **mark** files/folders (single, all, none), **Copy** to a clipboard, open the destination folder and **Paste**. Folders are copied recursively.
* **Writes go to FAT volumes only** (SD card, FAT32 USB stick): the EfiFs drivers are read-only, so NTFS/ext4/... volumes are *sources*.
  Names that FAT cannot store (`: * ? " < > |`) are replaced by `_`. Files over 4 GiB are split into `NAME.001`, `NAME.002`, ... (menu toggle; rejoin with
  `copy /b a.001+a.002 a` on Windows or `cat a.0* > a` on Linux). A split set that fails half way is removed again.
* After every file the copy is read back and compared by CRC32 (menu toggle "Verify"); a bad copy is deleted. A failed or cancelled file never stays behind half written.
  Existing names ask: overwrite / skip / keep both / overwrite all / skip all / cancel.
* Extra: text/hex viewer, file info, CRC32 of a file, new folder (on FAT), run another `.efi`.
* Input: Switch buttons (Vol+/Vol-/Power = Up/Down/Enter via SidebandButtonDxe), USB keyboard (`Space` mark, `A` all, `U` none, `C` copy, `P` paste, `V` view, `I` info,
  `M` menu, `Tab` volume list, `R` rescan, `N` new folder, `Backspace`/`Esc` up, `Q` quit, `F1`/`?` help) and the touch screen (tap = select, tap again = open, tap the `[ ]` to mark, bottom buttons).
  Everything is reachable with Up/Down/Enter alone.

Tested in QEMU (AAVMF, USB mass-storage devices with ext4 / NTFS / FAT32): ext4->FAT and NTFS->FAT copies compare byte-for-byte, a 4.29 GiB file splits into
`.001` (4294901760 B) + `.002` and the joined SHA-256 matches, a full destination is reported (`Volume Full`) and cleaned up. **Not yet tested on a Switch.**
Not supported: writing to NTFS/ext4/... volumes, BitLocker/LUKS volumes, volumes whose partition the firmware has no driver for (e.g. LVM, ZFS).
