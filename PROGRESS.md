# 作業進捗(トークン切れ対策: 段階ごとに保存。再開はこのファイルを読む)

## 方針
スリープ → HDMI の順。各段階を「調査→小さく実装→実コンパイル/ホストテスト→ここに記録」で閉じる。
検証環境: venv(`python3 -m venv`)、iasl(ACPICA をビルド)、gcc。WDK は無い。

## 完了
- [x] 現状把握(README / SLEEP-AND-MISSING)
- [x] 参照取得: switch-l4t-atf、hekate l4t.c、platform-t210-nx(DT)
- [x] S1 `acpi/t210/icosa/lpi.asl.inc` + DSDT フック(`SWITCH_LPI`)。`tools/check_dsdt_compile.py` で 3 構成 PASS
- [x] S2 `drivers/t210-icosa/drivers/SwitchSleep/`(PSCI ヘルパ + テスト)。`reference/atf/` に根拠コピー
- [x] `docs/SLEEP-DESIGN-ja.md`

## 完了(HDMI 前半・2026-11-18)
- [x] H0 参照取得: `CTCaer/switch-l4t-kernel-nvidia`(DC/SOR/DP 一式。取得可)。`reference/nvidia-dc/dp.c` に原本コピー
- [x] H1 `docs/HDMI-DESIGN-ja.md`(経路A: UEFI で GOP をドック側へ / 経路B: WDDM)
- [x] H2a `SwitchDisplay/src/dp_link.h` + L4T 原本との差分テスト(2160 通り一致)

## 完了(2026-11-18 追加: 不足点の点検)
- [x] `docs/GAPS-2026-11-18-ja.md`。再配布OKの上流を `reference/` に無改変で取り込み(nvidia-dc / atf / hekate-l4t / ms-pep)
- [x] fwfetch: `sc7entry` `sc7exit` `xusb_t210` を追加、Erista プロファイルに bl31/XUSB も追加(合成データのテスト追加、全PASS)

## 次
- [ ] H2b EDID パーサ + モード選択(ホストテスト)
- [ ] H2c DPAUX トランザクション層(模擬シンクでテスト)、リンク学習ステートマシン(模擬シンクでテスト。レジスタ層は抽象化)
- [ ] H2d SOR/DC のレジスタ手順(L4T `sor.c`/`dp_lt.c` から表を起こす)。ベースアドレスを一次資料で照合
- [ ] S3 PEP スケルトン(実機でブート確認できてから)

## 旧チェックリスト
- [ ] H0 参照取得: hekate `bdk/display`、L4T nvdisplay(公開リポジトリ名の確認が必要。CTCaer/switch-l4t-kernel-nvdisplay は取得不可)
- [ ] H1 設計書 `docs/HDMI-DESIGN-ja.md`(DC/SOR1/DPAUX、ドック検出 BM92T36、HPD、EDID、リンク学習)
- [ ] H2 ホストテスト可能な部分(EDID パーサ、DP リンク設定計算)を実装
- [ ] H3 実機で取るデータの一覧

## 注意
- 取得できなかったもの: switchroot/* の一部と CTCaer/switch-l4t-kernel-nvdisplay(認証要求)。
- 配布不可: NVIDIA/Broadcom ファーム、bl31.bin、sc7entry/exit.bin。

## 2026-11-20: fwfetch のドライブ文字まわりを修正(Switch の Windows は C: とは限らない)
- [x] `--deploy-gpu auto` / `--deploy-drivers auto` = 動いている Windows の `%SystemRoot%\System32\drivers[\TegraGpu]`。`%SystemRoot%` が無ければエラー(C: に決め打ちしない)。パスの `%VAR%` 展開(未定義はエラー)
- [x] `--auto` が、ドライブ文字の無いボリューム(FAT32 `switchroot` 領域など)も `mountvol` の一覧から `\\?\Volume{GUID}\` で探す。探索先の重複を大文字小文字・末尾 `\` 無視で除去
- [x] `Install-FwFetchStartup.ps1` はドライブ文字をタスクに書かない(`auto` で保存、スクリプトは実行時に `$env:ProgramData` から探す)。`FwFetchStartup.ps1` は古い文字のパスをいまの Windows に読み替え、存在しないドライブにはフォルダを作らずに止まる
- [x] Rust 単体テスト 5 件 + `run_tests.py` 5 件追加(Linux で全通過)。**Windows 実機・ARM64・PowerShell は未確認**。`build/*/fwfetch/` は CI が作り直す(この修正では触っていない)
- [x] 2026-11-20: `swagentsvc.c` / `swbatt.c` / `touchread.c` / `w64.cmd` / `tune.ps1` / `remove_win10.ps1` / `gm20bctl.c` の C: 固定を、実行中 Windows のシステムドライブ基準に変更。SD のブート領域は `kit/agent/findagent.cmd` が A〜Z → 文字なしボリューム(GUIDパス → 空き文字を実行時に選んで一時割り当て)の順に探す(Switchroot系の複数パーティションSDを想定、実機未確認・ビルド未実行)
- [x] 2026-11-20: `upstream-src/desktop` の boot/setup 系・w32/w64・各 ps1 も同様に変更(上流とは意図して不一致。`UPSTREAM-SOURCE.md` 参照)。boot.cmd / setup.cmd も findagent.cmd 経由(D〜K の固定リストをやめた)
- [x] 2026-11-20: `tools/testsign`・各 kits(t210-icosa / t214-hoag / switchdrivers-kits)のログと Battery のレポート、Wlan の trace の出力先を `%SystemDrive%` / `$env:SystemDrive` 基準に変更(33 ファイル。PowerShell 実行・構文確認は未実施)。`build/*/test-signing/` は CI が作り直す
- [x] 2026-11-20: hayato41200 の 2 リポジトリを `reference/hayato41200/`(無改変スナップショット)と `build/HAC-001/hayato41200/`(kits の再配布用の写し)に取り込み(上流が非公開になるため)。実機結果が詰まっているのは `Windows-for-Switch-Drivers/kits/Switch-Gpu/`(`COMPARE-B3c-ja.md`)
- [x] 2026-11-20: 照合用の上流を `reference/` に無改変で追加: `l4t-nvgpu-extra/`(fb_gm20b.c・flcn_gk20a.c・mm_gk20a.c ほか)、`linux-nouveau-v6.12/`(`vmmgf100.c` の `gf100_vmm_pgd_pde()` ほか)、`ruje0504-2/mesa-switch-woa/tegra-x1-wddm/`(`b1596cc`)、`ruje0504-2/winx/`(バイナリ除く)
- [ ] 未対応: TegraGpu の PDE(64KiB 構成 `(5<<32)` と hayato41200 の 128KiB 構成 `(3<<32)`)と、SMMU 前提(GPU アドレス bit34 を立てない)の照合。原典は `reference/linux-nouveau-v6.12/`・`reference/l4t-nvgpu-extra/` に揃った。照合してから(実機での確認も別に必要)

## 2026-11-24: 参照の差分更新と hayato 上流の取り込み
- [x] `reference/hayato41200/` を `Windows-for-Switch ba7def6` / `Windows-for-Switch-Drivers 3d32f29` へ更新(無改変、MANIFEST 再生成)。`build/HAC-001/hayato41200/kits/` も同じ版に
- [x] `reference/ruje-0504-2/mesa-switch-woa/tegra-x1-wddm/` を `16e0b75`(1112 ファイル)、`winx` を `36197a3` へ更新。winx の旧 manifest にあった `SampleDisplay.sys` / `sampledisplay.cat` を `EXCLUDED-BINARIES.sha256` に移した(29 件)
- [x] `drivers/t210-icosa/drivers/` を hayato 最新(旧 `28ff74c` と新 `3d32f29` を基準に 3 方向マージ)へ取り込み。**SwitchGpu は 0.4.79 で上流と完全一致(変更なし)**。Audio / Display / Wlan / Tegra210Gpio も取り込み済みで差分なし
  - SwitchTouch 1.0.0.5 → 1.0.0.7(長押し=右クリック、単タップが二度押しにならない修正)
  - SwitchFan: 手動ファン制御(1.0.0.3 の 11/23 版)を反映
  - SwitchBattery 1.0.0.8: 上流の DpCallback 解放を取り込み、こちらの ClassLock 取得(IRP 所有権修正)と併存させた(`SelfManagedIoCleanup`)
- [ ] 未確認: WDK ビルド・clang のホストテスト(この環境に無い)・実機。マージした 3 ドライバは Actions で通るか要確認
- [ ] 未対応: TegraGpu(ruje 由来)を ruje 最新(`windows/adapter.c` `adapter_reset.c` ほか)へ合わせる件。ABI ヘッダは `16e0b75` と一致済み。PDE(64KiB と 128KiB)・SMMU の照合も残り
- [ ] 未対応: app/SwitchCenter(上流 0.9.2)と hayato の UEFI R445H(DP Alt / hekate 音声)は取り込んでいない
- [x] 2026-12-10: test ブランチに上流の最新を取り込み(hayato41200 main `da18c18`、ruje0504-2 hdh001 `88f80ab`、ACPI R447/R448、全ブランチ確認)。ホストテストとリポジトリ内チェックは通過。ビルド(WDK)・実機・DSDT の iasl コンパイルは未確認。GTDT Always-on は winx 側に要反映、SwitchRender/SwitchIdd は CI 未統合。詳細は `_UPSTREAM-SYNC-20261210-ja.md`

## 2026-12-21: gpuping 実機ログを TegraGpu に反映、SwitchGpu との契約チェック
- [x] 実機ログ(`winx-test:clean/gpuping/logs/20261220-erista-v092`)と `t210_power.c` の手順が一致することを確認し、そのログの初期状態を再生する `tests/test_power.c` のケースを追加
- [x] `t210_clock.c`: SwitchGpu 0.12.x の実機知見(LOCK 後 100µs 待ち、SEL_VCO 読み戻しのポーリング、切り替え中だけ出力ディバイダ 1:2)を反映。`tests/test_clock.c` に対応するケースを追加(待ちを外すと失敗することを確認)
- [x] `tools/check_switchgpu_contract.py`: SwitchGpu と TegraGpu の定数・手順を突き合わせ(27 件一致、説明つきの差 2 件)。`build.py` から実行
- [x] 上の「PDE(64KiB `(5<<32)` と 128KiB `(3<<32)`)」は、現在の SwitchGpu が `(5ull << 32)` で同じなので解消。SMMU(bit34)の照合は未対応のまま
- [ ] 未確認: 上記の `t210_clock.c` の変更は実機・WDK ビルド未実施(ホストの模擬モデルのみ)。768MHz 行は SwitchGpu 側に対応がなく実機未確認
- [ ] 環境メモ: `tests/test_debug_report.py` はこの環境で clang の sanitizer がリンクできず失敗(コードの失敗ではない)。mesa-switch-woa の完全なチェックアウトが無いため `build.py --host-only` 全体は未実行


## 2026-12-22: ドックの DP リンク喪失から復帰(Erista TegraGpu)
- [x] `windows/dock.c`: 学習済みリンクがレーン状態を失った場合(`TG_DP_TRAINING_FAILED`)、USB-C の抜き差しまで停止せず、抜けた時と同じ経路で破棄して再検出する。最大 3 回、約 60 秒安定すると回数を戻す(`windows/dock_relink.h`、`tests/test_dock_relink.c`)
- [x] きっかけは steck0714/ios-on-switch-lmao の `drivers/SwitchDisplayPort`(リンク喪失で再学習)との突き合わせ。L4T `dp.c` / `dp_lt.c` も再学習する。コードはコピーせず独立に実装。同リポジトリのファームウェアは一切取り込んでいない
- [ ] 未確認: WDK ビルド・実機。再接続通知のあと Windows がモードを設定し直すかは実機で確認が必要。`dock.c` 側の分岐はホストテストの対象外(回数制限のみテスト)
- [ ] 上の H2b〜H2d は、Erista では `TegraGpu/platform/t210_dpaux.c`・`t210_dp_link.c`・`windows/dock.c` が実装済み
