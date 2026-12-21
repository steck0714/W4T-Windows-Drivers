# 上流の取り込み — 2026-12-21 (test ブランチ)

12-18 の取り込み(`b495a3c`)以降に動いた上流を、各リポジトリを全ブランチ fetch して照合した。動いたのは次の 2 件。

## 取り込んだ上流
| 出典 | 範囲 | 内容 | 反映先 |
|---|---|---|---|
| hayato41200/Windows-for-Switch-Drivers | `19e1826` → main `93709a6`(2026.12.21、78 ファイル: 追加 31・変更 47) | 画面 1.13.43 の **GPU モード**(実験的・初期値オフ。UMD の drawbridge / dxvkbridge / presentbridge、新規 dwmrev・dwmtrace・flipemu・mergedpanel・srcprobe)、GPU 0.23.13、SwitchCenter 0.15.1(GpuDesktop.cs)、SwitchPatcher 0.7.2、タッチ 1.0.0.9(スクロール後の誤タップ)、キット Switch-Watch / Switch-Render / Switch-Display、`mesa/patches`(libelf を NVK から除去)、`mesa/licenses`(15)、`release/notes/2026.12.21.md`、`release/Make-Release.ps1` | `drivers/t210-icosa/` |
| ruje0504-2/mesa-switch-woa | tgd3d-vulkan `f5327b6` → `6ce0293`(6 コミット、`tegra-x1-wddm/` は 47 ファイル: 追加 19・変更 28) | KMD の通常割り当て上限を RAM から決める(低メモリ時の下限)、DVFS の PMIC 処理を DispatchGate の外へ・停止の再確認、runtime 所有コンテキストの間接パケット(WebGL2 の transform feedback など)、`check_memory_ceiling.py`。**上流の注記: ハードウェア未使用の候補** | `reference/ruje-0504-2/mesa-switch-woa/`(無改変)、`tools/ci/mesa-switch-woa.rev` |

## 方法と判断
- hayato: 変更ファイルごとに `git merge-file`(基点=上流 `19e1826`、相手=上流 `93709a6`、自分=W4T のファイル)。W4T の独自修正(クレジットブロック、`%SystemDrive%`、`ForceInclude` 等)は残り、**衝突は README.md(2 か所)・README-ja.md(1 か所)のみ**。この 2 つは従来どおり適用していない。新規 31 ファイルはそのまま追加(`.c/.cpp/.h` は上流側に SPDX / 著作権表示があり、`check_credits.py` を通る)。
- mesa-switch-woa: `reference/` は前例(12-12)どおり上流のまま更新し、`MANIFEST.sha256` を作り直した(2249 → 2268 エントリ。変更・追加は 47、それ以外の既存エントリは更新前と同じ)。CI のピン `mesa-switch-woa.rev` も同じコミットにした。`external/mesa-switch-woa/` の 11 ファイルは新旧で同一のため変更なし。
- ピンを上げたのは「参照コピーとピンを同じコミットに揃える」前例に合わせたため。ただし上流の変更はハード未使用の候補で、W4T のビルド対象は変えていない。戻す場合は `.rev` を `f5327b6fd6222b4ef9ddec3d9e4d5621a2185047` にする。

## 確認したこと
- `tools/check_credits.py`(252 ファイル、0 件)、`check_hwid_matrix.py`、`check_abi_sync.py`、`check_acpi_resources.py`、`check_build_inputs.py`(0 problem)、`check_no_proprietary.py`: 通過。
- `tools/check_swbatt_bridge.py --woa`: 旧ピン `f5327b6` と新ピン `6ce0293` のどちらでも OK。
- `tools/run_host_tests.sh`: 59 件通過・1 件失敗。失敗は t214-hoag SwitchAudio の `test-dma-retirement.py` で、この環境に ASan ランタイムが無いためのリンクエラー(変更前も同じ)。`MESA_DIR` を新旧どちらに向けても TegraGpu のモデルテストは同じ理由で失敗し、差は出ない。

## 変化なし(全ブランチ)
- hayato41200/Windows-for-Switch(UEFI/DSDT): main `83a5d7d`。DanilKhmyrov/windows-switch: main `7aa72c7`(12-18 に確認済み)。
- ruje0504-2/Windows-for-Switch-Drivers(`88f80ab`、sc7 系は取り込まない方針のまま)、ruje0504-2/windows-switch(`810ea37`)、ruje0504-2/winx(`5fd4994`)。
- hayato41200/Windows-for-Switch-Drivers の他ブランチ(notes-ota-2026.12.21、readme-2026.12.21、release-2026.12.21)は、いずれも main に取り込み済みの内容(release-2026.12.21 は main の 2026.12.21 リリースそのもの)。

## 未実施・未確認
- `reference/` と `build/HAC-001/hayato41200/` の hayato 無改変スナップショットは更新していない(12-10 の方針のまま)。
- 画面ドライバー 1.13.43 の GPU モードは、DXVK・Mesa NVK・Vulkan ローダーの x64 / ARM64 ビルドを伴う。W4T の CI(`tools/ci/drivers-t210.json`)にはまだ入れていない。
- ドライバのビルド(WDK / ARM64)と実機は未確認。上流のリリースノートは、GPU モードの長時間利用が未検証で、開発中に BSOD が 1 回出たと記している。
