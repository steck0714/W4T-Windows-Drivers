# Tegra210Power (Erista PEP, 骨組み / 既定オフ)

`drivers/t214-hoag/Tegra214Power`（ruje0504-2 `codex/sc7-neon-fixes`、MIT）の PoFx
プラットフォーム拡張ドライバを Erista (T210, HAC-001) 向けに移した骨組みです。

## 現状
- **既定では何もしません。** `Parameters\EnableIdle=0`（既定）の間は CPU もペリフェラルも
  PoFx に受理させず（`DeviceAccepted=FALSE`）、Windows 標準の動作のままです。
- チップ判定は HIDREV(0x70000804)&0xfff0 == **0x2110**（Erista）。Mariko(0x2120) では
  `STATUS_NOT_SUPPORTED`。0x2110 は hekate の定義からの推定で、**実機未確認**です。
- ACPI は `SWOA1001`（`acpi/t210/icosa/pep.asl.inc`、`-D SWITCH_ERISTA_PEP` のときだけ DSDT に入る）。
  Lite の `SWOA0E01` は Erista では DISP の HID と衝突するため使いません。
- CI の `drivers-t210.json` と既定キットには入れていません（`build/models.json` の
  `ignore_dirs` に追加済み）。試すときは `Build-Driver.ps1 -Wdm` で手元ビルドします。

## 使えないもの / 注意
- Lite の ATF パッチ 0007–0010（BPMP SC7 準備、PMC_SECURE_SCRATCH119）は Mariko 専用で、
  Erista では使えません。Erista の SC7 は hekate が用意する sc7entry/sc7exit に依存します。
- `EnableIdle=1` や C7/CC6 を Erista で有効にした挙動は **未検証** です。Switchroot の
  Erista 用 DT は c7 を無効にしています。S4（docs/SLEEP-DESIGN-ja.md）の実験用であり、
  常用設定にはしないでください。`EnableSc7` も既定 0 のままです。
- WDK ビルドも実機テストも未実施。ホストテストのみ（`tests/*.py`、PSCI ID・状態機械・
  ゲート動作）。

## テスト
`CC=clang python3 -I tests/test-processor.py` / `tests/test-notifications.py`
（`tools/run_host_tests.sh` が自動で拾います）。
