# t214-hoag/TegraGpu を ruje 最新の表示統合版へ移行 — 2026-11-30 (test ブランチ用)

土台: ruje0504-2/mesa-switch-woa `tgd3d-vulkan` 2ba0c60 の `tegra-x1-wddm/`(旧: 216dfb2 系の描画専用コピー)。
適用: zip をリポジトリ直下に展開して上書き。削除するファイルはありません(CHANGED-LIST.txt が全件)。

## 上流から取り込んだもの
core / platform / windows の全更新、panel(VidPN/scanout)、NVDEC、t214_dc、TDR 再起動修正(244d138)ほか。
W4T が以前バックポートしていた 244d138 相当(adapter_reset.c / platform_io.c)は上流版に置き換え(中身は同じ)。

## W4T 独自として残した/重ねたもの
- INF(probe 0.1.0.60 / render 0.1.0.66): ファームウェアをコピーしない(リポジトリにも同梱しない方針)。
- build.py: ファームウェア任意、`--woa`(SwitchFan ブリッジヘッダ)、`TG_D3DGPU_PA_HAS_PADDING` 検出、`write_firmware_note`、
  `-D_CRT_SECURE_NO_WARNINGS`。上流の `--display` / `--native-test-version` / NVDEC 関連オプションは取り込み。
- root_table.h/.c, paging_buffer.c: `TG_PA_PADDING()`(WDK 10.0.19041 に Padding メンバが無いため)。
- tests: `tg_aligned.h`(MSVC CRT に aligned_alloc なし)、test_execute_init/test_gr_draw/test_gr_context に適用。
- windows/*_abi.h、tools/nvkmd_windows/、build_windows_icd.py、mesa-windows-icd.patch(Windows NVK ICD)。
- `integration/`: 上流の SwitchFan ヘッダ(tests/test_dvfs_windows.c, test_platform_threads.c が include)。

## ビルド入力の変更(重要)
`--mesa` は **mesa-switch-woa のチェックアウト**が必要(core が `nouveau/vulkan/nvk_mme_slots.h` を include)。danfromtico/mesa-switch
0ff52079 単体ではホストテストが通りません。`.github/workflows/build-lite-gpu.yml` の `--mesa` を
`external/mesa-switch-woa` に変更済み。`tools/ci/mesa-switch-woa.rev`(4b002d5)は据え置き(4b002d5 でもホストテスト通過を確認)。
build.py は depth-1 チェックアウトでも、そのヘッダがあれば通します(祖先判定ができないため)。

## 付随修正
前回の push で入った `mesa/buildenv/deps/{compat/sys/ioccom.h,bindgen-include/endian.h}` が `tools/check_credits.py` に落ちていたため、
W4T-CREDIT ブロックを追加(出典 hayato41200 gpu-h3 ebe0b13、GPL-2.0)。

## 検証
- 実施: build.py のホストテスト(core/platform/tests、gcc/clang、ASan なし)全件 PASS(Mesa は woa 2ba0c60 と 4b002d5 の両方)。
  tools/run_host_tests.sh 22 件 PASS、check_abi_sync / check_acpi_resources / check_hwid_matrix / check_no_proprietary / check_credits OK。
- **未実施**: `windows/` の KMD 層のコンパイル(WDK・clang-cl なし)、`--display` / `--render` / `--probe` パッケージのビルド、
  tests/test_*_windows.c、CI(UNTESTED のまま)、実機。
- ACPI: 表示パッケージは Display A / POST フレームバッファ / 3 本目の割込みが ACPI ノードに必要。無い場合は従来どおり描画専用で動く設計
  (`PanelAvailable=false`)だが、実機未確認。t210-icosa(Erista)側の TegraGpu は今回触っていない。
