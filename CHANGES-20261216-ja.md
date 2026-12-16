# 更新 2026-12-16（`winx-test` ブランチ）

コードの変更は無い。12-15 に「ビルド未確認」だった patch 0026(GTDT Always-on)のビルド確認と、上流の再確認の記録。

## ビルド確認
- `ba68caf` の tree でオプションなしの `./build.sh` を実行し、`out/bl33.bin`(1048576 B)まで通った。`make-bl33.py --verify` も OK(静的検査のみ)。
- sha256: `f4dc135bbee331af4bc05478cecf423d18f6967c7cb086083f21917e0629bc13`(ビルド日などで変わりうる)
- ビルドした tree の `Gtdt.aslc` に `EFI_ACPI_6_2_GTDT_TIMER_FLAG_ALWAYS_ON_CAPABILITY` が入っていることを確認した。
- 未確認: QEMU、実機、`--woa` 等のオプション付きビルド。

## 上流
- hayato41200 ×2、ruje0504-2(winx / Windows-for-Switch-Drivers / windows-switch / mesa-switch-woa / turbo-switch-vulkan)、DanilKhmyrov/windows-switch を全ブランチ clone して確認。この builder に入れるものは無かった。
- DanilKhmyrov `31aaf8a` の SD 修正は OLED 用の別系統の UEFI パッチ列で、`test` ブランチの `drivers/t214-aula/upstream-src/` に入れた。
  この tree の `get_timer()` はミリ秒(`Include/Shim/TimerLib.h`)なので、あちらの「8 ms タイムアウト」の不具合は無い。

## L4tIniFix を追加(`clean/l4t-inifix/`、`.github/workflows/l4t-inifix.yml`)
- SD を区画し直したあと、hekate の L4T 用 ini の `rootdev=mmcblk0pN` を、`id=` と同じラベルの ext4 の区画番号に合わせて直す UEFI アプリ。
  触るのは `mmcblk0p` の後ろの数字だけ。キー入力(Y / Enter)の確認が無ければ書かず、元のファイルは初回だけ `.bak` に残す。
- 確認したこと: ホストテスト(正解は sfdisk の番号)と、QEMU(AArch64 virt + EDK2)上の MBR / GPT / 論理区画の実イメージでの実行(37 項目)。
  ビルドは ubuntu / clang / lld-link で、CI と同じ手順を手元でも再現して通した。
- 未確認: 実機(Switch の SD コントローラ越しの BlockIo / FAT 書き込み、ボタンでの Y / Enter、bl33 メニューからの起動)。
- 制限: `\bootloader` を持つ FAT 区画が複数ある SD では、解析と書き込みの区画がずれる可能性がある(`clean/l4t-inifix/README.md`)。
- 提供されたビルド済みの `L4tIniFix.efi`(sha256 4358260c…)は QEMU テストを通ったが、手元の再ビルド(bdc5adb2…)とはバイト一致しない。
  リポジトリには入れず、CI の成果物を使う。

## パッチ 0027: Lite 用 PEP0 ノード（既定オフ）
- ruje0504-2/winx `codex/sc7-neon-fixes` を確認。DSDT の `SWITCH_LITE_PROCESSOR_IDLE`（PEP0、HID `SWOA0E01`）だけを
  `#ifdef` で囲んだまま取り込みました。マクロを定義しない限り DSDT は変わりません（steck0714/winx 2a081e2 と
  ruje0504-2/winx hdh001-hekate-sd の両方に `git apply --check` 済み。iasl での DSDT コンパイルと実機は未確認）。
- 取り込まなかったもの: `patches/atf/0007-0010`（Mariko 専用の BPMP/SC7 準備。Erista の SC7 は hekate の sc7entry/sc7exit に依存するため使えません）、
  `SWITCH_LITE_SLEEP` の PWRB `_DEP/_S0W`/PMU_EXT 割り込み 118（B01 専用、対応するドライバ側が test ブランチで保留中）、`Tools/sc7-package`。
- Erista 側の対応物は test ブランチの `Tegra210Power` + `acpi/t210/pep.asl.inc`（`SWOA1001`、既定オフ）。

