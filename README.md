# winx-bl33-builder

Nintendo Switch (Erista 優先) 用 `bl33.bin` を **edk2-stable202611** で 0 から作るビルダー。
steck0714/winx を土台に、hayato41200 / ruje0504-2 を参照リポジトリとして毎回取得する。

## 使い方
    sudo apt-get install -y git python3 python3-venv build-essential uuid-dev gcc-aarch64-linux-gnu acpica-tools
    ./build.sh            # EfiFs(NTFS/exFAT/ext4/XFS/Btrfs/F2FS/EroFS)入り
    ./build.sh --no-fsdrv # FAT のみ
結果: `out/bl33.bin`, `out/bl33.bin.sha256`, `out/sources.txt`(取得コミット), `out/build.log`

## 方針
- 毎回 `work/` を消して全部取り直す。キャッシュ・「あればスキップ」分岐なし。取得/パッチ/移行ルールの失敗は即停止。
- steck0714 のツリーは 202402 風の DSC と新しい FDF が混在 → `tools/migrate_edk2_202611.py` が規則ごとに変換し、
  空振り（0件変更）はエラー。`tools/check_refs.py` が INF 参照の存在を検査。
- EfiFs v1.13 と GRUB / gnu-efi はコミット固定＋照合。
- `make-bl33.py --verify`、XUSB ファーム GUID 非混入チェック、SHA256 出力。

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
（W4T `test` ブランチの `acpi/t210/` と同じ内容。`SWITCH_ERISTA_GPU` で囲んであるので付けなければ AML は変わらない）。割り込み（`SWITCH_ERISTA_GPU_IRQ`）は試験後まで付けない。
確認したこと: パッチ後の DSDT を iasl でコンパイルでき、フラグなしの AML は変更前と同一。確認していないこと: 実機、EDK2 のフルビルド。
`SWOA0E01`（SwitchDisplay）はこのビルダーの DSDT にまだ無い（hayato の DSDT にはある）。

## ビルドオプション一覧（2026-12-09 時点）
| オプション | 内容 | 状態 |
|---|---|---|
| (なし) | EHCI スタック（SWITCH_USB）。既定・既知の動作構成 | ビルド+静的検証 |
| `--no-fsdrv` | EfiFs を入れない（FAT のみ）。`check_refs.py` が EfiFs 参照不足で止まる既知の問題あり | — |
| `--woa` | xHCI + UsbPowerAuditDxe（XUSB ファームを ESP から読む） | 実機未確認 |
| `--fast-init` | UsbPowerAudit の開始を 10 秒 → 0.5 秒、青画面抑止（`--woa` 必須、patch 0014/0015） | 実機未確認 |
| `--sd-fast` | SdMmc 50 MHz ハイスピード + 25 MHz への自動フォールバック（patch 0016） | 実機未確認 |
| `--erista-gpu` | DSDT に `ACPI\SWOA0F02`（Erista GPU）を追加 | iasl のみ確認 |
| `--ruje-uefi` | ruje0504-2/winx に steck をマージしたものを土台にする | 静的検証のみ |
| `--erista-dock` | 純正ドック表示（`--ruje-uefi --woa --erista-gpu` を含む） | 実機未確認 |
| `--erista-wifi` | 内蔵 Wi‑Fi 引き継ぎ（`--erista-dock` と併用可） | 実機未確認 |
| `--joycon` | Joy-Con ACPI（`--ruje-uefi --woa --erista-gpu` を含む、FAN_DUTY=76） | 実機未確認。入力ドライバ `WinXJoyConInput` は未実装 |
| `--hayato-extras` / `--hayato-touch` | hayato41200 の SwitchMenuApp / SwitchTouchDxe を追加 | 静的検証のみ |
| `--gpu-probe` | `out/GpuProbe.efi` を追加 | — |
| `--skip-patch=NNNN` | 指定番号のパッチを飛ばす（切り分け用） | — |

パッチは `patches/0001`〜`0018` を番号順に適用（steck0714/winx 最新に対し全件 `git apply` 成功を 2026-12-09 に確認）。
`0019`〜`0020` は switchroot レイアウト用（2026-12-11 追加。確認できたのは snapshot の `SwitchBootEntries.c` / `LiteHomeBoot.c` に当たることだけで、0001〜0018 を順に当てた状態での確認は未実施）。

## 未確認
実機での動作は未確認（ビルドと静的検証のみ）。SWITCH_EXCFB(FbExceptionHandlerLib)は 202611 未対応。

## TimerLib（`patches/0003-switch-arch-timerlib.patch`）
- edk2-stable202611 の `ArmArchTimerLib` は、遅延計算の周波数を CNTFRQ_EL0 から読む（202402 は `PcdArmArchTimerFreqInHz`）。
  EL3 側が CNTFRQ_EL0 を 19.2 MHz にしていない場合に備え、`NintendoSwitchPkg/Library/SwitchArchTimerLib`（本家との差は周波数 19.2 MHz 固定と関数の STATIC 化だけ）を TimerLib にする。
- 変わらないもの: `TimerDxe`（10 ms 周期割り込み）・RTC（Max77620 / Virtual）・`SmBiosTableDxe` は、202402 のときと同じく CNTFRQ_EL0 を読む。
  実機の CNTFRQ_EL0 が 19200000 でないと、TimerLib（固定値）とこれらの間でずれる。確かめるには `tools/timer-check` を UEFI Shell で実行する（下記）。
- 確認したこと: `./build.sh` のフルビルド（`-Wall -Werror`、警告なし、FVMAIN_COMPACT 88%、`make-bl33.py --verify` OK）。リンクされるのは SwitchArchTimerLib のみで、本家 ArmArchTimerLib は 0 件。
  QEMU（AArch64 virt、GICv2、Cortex-A57）上の UEFI Shell で `tools/timer-check/run-qemu.sh` を実行し、SwitchArchTimerLib 版・本家版とも 27 項目 PASS。ライブラリ内部だけ周波数を半分にした改変版は 15 件 FAIL になる（検出できることの確認）。
- 確認していないこと: 実機、bl33.bin の起動（QEMU では動かせない）。QEMU は CNTFRQ_EL0 が 62.5 MHz なので、固定 19.2 MHz の遅延は実時間で約 3.3 倍短くなる。これは想定どおりの挙動で、Switch では一致するはず。

### tools/timer-check
`TimerCheck.efi`（TimerLib の検査と CNTFRQ_EL0 / CurrentEL の表示）。最終行は `RESULT: PASS` または `RESULT: FAIL (n)`。何も書き込まず、リセットもしない。
- 仮想環境: `./build.sh` のあとで `tools/timer-check/run-qemu.sh`（要: `qemu-system-arm qemu-efi-aarch64 efi-shell-aa64 mtools dosfstools`）。`out/timer-check/` に FAT イメージ・両版の .efi・シリアルログが出る。
- 実機（土曜の確認）: `out/timer-check/TimerCheck-switch.efi` を SD の FAT 側に置き、UEFI Shell から実行して `CNTFRQ_EL0` の行を見る。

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
