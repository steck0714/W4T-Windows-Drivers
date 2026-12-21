# 修正 — 2026-12-21: Switch-Display がビルドから消える問題 (test ブランチ)

## 症状
`build: driver sets from fd054f4a` で `build/HAC-001/drivers/Switch-Display/` が削除された。
`BUILD-INFO.md` は `switchdisplay: FAIL (optional) Inf2Cat failed`。optional なので実行全体は成功扱い。

## 原因
上流 2026.12.21 の `switchdisplay.inf` (1.13.43) は GPU モード用の 7 ファイル
(swrumd.dll、DXVK、Vulkan ローダー、NVK) も要求する。W4T の CI はこれらをビルドしない。

## 修正
- `tools/ci/filter_inf.py`(新規): 指定した CopyFiles セクションと、そのファイル行を除いた INF の写しを作る。
- `tools/ci/drivers-t210.json`: switchdisplay に `inf_drop_sections` を追加。
- `tools/ci/gen_driver_lists.py`: 新しいキーを許可。
- `tools/ci/Build-AllDrivers.ps1`: 写しの INF でパッケージする。リポジトリの INF は上流のまま。
- `tools/ci/tests/test_filter_inf.py`(新規) と `tools/run_host_tests.sh`: CI がビルドしないファイルを INF が要求したら失敗する。

結果のパッケージは表示専用(GPU モードなし)。SwitchCenter は System32 に swrumd.dll と NVK が無ければ
GPU モードを「使用可」にしない(`GpuDesktop.Available`)。

## 未確認
Windows / WDK でのビルド(Inf2Cat)と実機。
