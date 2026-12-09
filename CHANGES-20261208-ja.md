# 更新 2026-12-08（`winx-test` ブランチ）

## 修正
- `patches/0005-boot-entries-winpe-by-path.patch` を追加。`snapshot/` にだけあった `SwitchBootEntries.c` の変更を、実際に bl33.bin に入るようにした。
  - Rescue (WinPE) / WinPE (Lite NV / Lite WR) を、それぞれのパスで一覧に出す（`mWinPeLoaders`）。
  - 「WinPE インストーラ」判定を `\sources\boot.wim` の有無だけにした。マーカーファイルや `winx-install` フォルダがあるだけで、インストール済み Windows が「WinPE installer (manual)」と表示される誤りをなくす。

## 確認
- `./build.sh` フルビルド OK（`make-bl33.py --verify` 静的検査 OK）。ビルド後の `SwitchBootEntries.c` は snapshot と同一。
- 実機は未確認。

## 残り（触っていない）
- snapshot の `I2cLib.c` は patch 0002 未反映、DSC/FDF は `ArmGicDxe.inf` のまま、`RescueSdBoot.c` は INF に載っていない。いずれも build.sh 経由のビルドには影響しない。

## 追加（L4T / LineageOS）
- `patches/0006-boot-entries-l4t-uefi-direct.patch` — 起動メニューが `\EFI\SwitchL4T\grubaa64.efi` を「L4T Ubuntu (UEFI direct)」として検出。
- `tools/l4t/l4t_uefi.py`（+ `tests/`、venv の pytest 7 件 OK）— kernel の EFI スタブ検査、`grub.cfg` 生成。
- `docs/l4t-from-winx-ja.md` — 導入手順・hekate ini 雛形・不確実点。LineageOS は UEFI 直接起動が現実的でないため hekate 経由。
- 実機未確認。`./build.sh` フルビルド OK（verify OK）。

## 追加（初期化待ち）
- `patches/0007-boot-menu-wait-for-storage.patch` — 起動メニューは開いた時に 1 回だけ SD を走査していた。SD やファイルシステムドライバの初期化が遅いと、再起動するまでエントリが空のままだった。見つかるまで最大約 10 秒（0.5 秒刻み、2 秒ごとに ConnectAll）再試行する。
  - 副作用: SD に OS が無い（走査が空になる）場合も、メニューが出るまで最大約 10 秒かかる。
  - 原因は症状（初期化完了まで待たないと起動できない）からの推定。実機未確認。
- `./build.sh` フルビルド OK。

## 追加（起動時に初期化を先に終わらせる）
- `patches/0008-bds-finish-storage-before-menu.patch` — `PlatformBootManagerAfterConsole` の `ConnectAll` 直後で、起動エントリの走査が成功するまで（最大約 10 秒、2 秒ごとに ConnectAll）待つ。メニューや自動起動はその後に始まるので、初期化の途中で起動して固まる状況を避ける。すでに見つかれば待たない。
- 「青画面」はこのツリーの winx 側コードには見当たらない（hayato 由来の混ぜ込みの可能性）。0008 では消していない。
- `./build.sh` フルビルド OK。実機未確認。

## 追加（ボード初期化の待ち合わせ・即時化）
混ぜた構成（`--woa`）では UsbPowerAuditDxe（hayato41200 由来のボード初期化: USB-C/充電、XUSB、クロック、ファン、バックライト、タッチ電源）が、ロード後 10 秒のタイマーで動き、OS ローダー起動後に割り込んで起動画面で固まる原因になっていた、と推定。
- `0012` UsbPowerAudit が「開始」と「完了」のマーカープロトコルを出す（完了は RunTest の全 return の後）。
- `0013` BDS は、開始マーカーがあれば完了マーカーまで最大 60 秒待ってからメニュー／自動起動に進む。**この待ち合わせが固まり対策の本体**（初期化の中身は変えない）。
- `0014` + `build.sh --fast-init`: 初期化の開始を 10 秒後 → 0.5 秒後にする（`--woa` 必須）。10 秒待ちの理由（他ドライバのロード待ち）が不明なので任意指定。**実機未確認**。
- `build.sh` の不具合修正: `--woa` / `--erista-gpu` 等のオプションを付けると、`edksetup.sh` にオプションが引き継がれて必ずビルド失敗していた（`set --` で解消）。
- 確認: `./build.sh`（既定）と `./build.sh --woa --fast-init` の両方でフルビルド OK。`-DSWITCH_FAST_INIT=1` が UsbPowerAudit のコンパイルに入ることを確認。

## 追加（`--fast-init` の強化と速度調査）
- 青画面の正体: UsbPowerAuditDxe が起動後に `EFI_WHITE | EFI_BACKGROUND_BLUE` で画面を消去し、数百行のログを出していた（`St->ConOut->SetAttribute/ClearScreen`）。
- `patches/0015-usbpoweraudit-fast-init-quiet-poll.patch`（`--fast-init` のときだけ有効）:
  - 初期化の間、ConOut を出力を捨てるコンソールに差し替えて戻す。青画面とログ描画がなくなる（ログは見えなくなる）。
  - BM92T の状態確認を 1 秒間隔×10 回 → 0.1 秒間隔×30 回（最大 3 秒）。3 回連続で安定という判定は同じ。
  - OTG／充電器が何も繋がっていないときの待ちが、10 秒 → 3 秒になる。
- 速度調査（SdMmcDxe）:
  - コマンドごとの 1 ms の待ちは、カード初期化後は全ビルドで外れている（`mSdFast`）。
  - SD は 25 MHz・4bit のデフォルト速度で、50 MHz ハイスピードは使っていない（`f_max = 25000000`、`host_caps` に HS なし）。約 12 MB/s が上限。
  - `--sd-fast`（新規。`SWITCH_SD_FAST`）で 1 回の要求を 128 KiB にし、Auto CMD12 を使う。**実機未確認**。ハイスピード化は未実装。
- 確認: 既定、`--woa --fast-init --sd-fast` の両方でフルビルド OK。

## 追加（SD ハイスピードと自動フォールバック）
- `patches/0016-sdmmc-hs-with-fallback.patch`（`--sd-fast` のときだけ有効）:
  - `host_caps` に HS / HS_52MHz を足し、`f_max` を 50 MHz にする（初回の試行）。
  - HS でカード初期化に失敗した場合、または 128 KiB×4 か所（先頭・1/4・1/2・末尾）を 2 回ずつ読んで失敗か不一致があった場合は、HS を止めて電源を入れ直し、25 MHz のデフォルト速度で初期化し直す（`[SDDIAG] falling back to default speed (25 MHz)` がログに出る）。再試行は 3 → 4 回。
  - 起動中に HS が使えなくなった場合の実行時の切り替えはしていない（初期化時のみ）。
- 確認: `./build.sh --sd-fast` フルビルド OK（verify OK）。実機未確認。

## 追加（MouseCursorDxe の毎周期の負荷）
- `patches/0017-mousecursor-poll-cost.patch` — 20 ms ごとの処理から、動作を変えずに次の 2 つを省いた。
  - `SetTimer` の再設定: 周期が変わるときだけ呼ぶ。
  - ハンドル一覧のメモリ確保・解放: 16 個までのスタック配列に `LocateHandle` で受け取り、足りないときだけ `LocateHandleBuffer` に切り替える。
- host-test（mousecursor）に `LocateHandle` のモックと、17 個以上のハンドル時のフォールバック、通常時にプール確保をしない確認を追加。OK。

## 追加（待ちの二重化の解消・ruje 版との比較・静的解析）
- `patches/0018-bds-menu-no-double-wait.patch` — BDS が SD の待ちを済ませたら（`gWinxStorageWaited`）、メニュー側の再試行は 1 回だけにする。SD に OS が無いときの最大待ちが約 20 秒 → 約 10 秒。
- ruje0504-2/winx との比較: ClockManagement / FanDxe / TouchPanel / SmBios / UsbPowerAudit の差分は Mariko・Lite（B01）・ドック表示などの機種別の追加で、Erista 向けの不具合修正は無かったため取り込んでいない。
- cppcheck（warning/performance/portability）を Drivers と Library に実行: 実害のある指摘は無し（符号付き 1<<31、void* 演算、意図的な `base[0x1A] = base[0x1A]`（W1C）、フォントの未使用変数など）。ポーリングループは全て上限あり（SdMmc / TouchPanel）。例外ハンドラの `for (;;)` は停止が目的。
- `./build.sh` フルビルド OK。

## Erista 純正ドック / USB Wi‑Fi 向けビルド指定（実機未検証）
- `./build.sh --erista-dock`: ruje 版を土台に `--woa --erista-gpu` を含め、`SWITCH_BOARD_ERISTA` / `SWITCH_ERISTA_DISPLAY` / `SWITCH_DOCK_DISPLAY`（DP HPD 準備＋ドック表示 ACPI）を有効化。
- `./build.sh --erista-wifi`: `SWITCH_WIFI_ERISTA`（内蔵 Wi‑Fi 引き継ぎ）を有効化。`--erista-dock` と併用可。
- 修正: ruje 統合時に `WindowsDrivers` を削除していたため Dsdt.asl の `t214_resources.h` include が失敗していた。UEFI 側が include する WindowsDrivers 内ヘッダ（GPU・Wi‑Fi）だけ残すようにした。`--erista-dock --erista-wifi` 併用で bl33 生成と静的 verify を確認。
- USB Wi‑Fi ドングルはフラグではなく xHCI（`--woa`）と UsbPowerAudit の VBUS/BM92T 経路が動くかで決まる。ドック表示・内蔵 Wi‑Fi は ruje 側でも実機確認なし。

## Joy-Con 対応ビルド指定（実機未検証）
- `./build.sh --joycon`: ruje 版の `SWITCH_JOYCON`（Joy-Con 用 ACPI `AcpiTablesJoyCon` ＋ Windows 側 `SwitchJoyCon` ドライバ向け）を有効化。`--ruje-uefi --woa --erista-gpu` を含み、`SWITCH_FAN_DUTY=76`（FanDxe が共有 5V レールを準備する前提）を付ける。ビルドと静的 verify は通過。
- 未実装: UEFI の WinX メニューを Joy-Con で操作するための `WinXJoyConInput` プロトコルの提供ドライバ（メニュー側は読む処理のみ）。レール電源・UART・コントローラー初期化・HID レポート・再接続が必要で、hekate の `bdk/input/joycon.c` が参考。起動経路に入るため実機なしでの追加は見送り。
