# t214(Lite) → t210(Erista) 移植 第1段階（2026-11-30）

## i2c/（そのまま適用してよい範囲）
- `drivers/t210-icosa/drivers/Tegra210I2c`: t214-hoag の DriverVersion 7 を移植（I2C5 の DFLL 調停リトライ、I2C5 ゲート）。
  - ゲート用ヘッダは `src/tegra_i2c5_gate.h` としてローカルに置き、include を相対パスから変更。
  - INF は DriverVer を 1.0.0.6 に更新。t214 側のデバッグ用 DeviceDesc（TDR-trial）は持ち込んでいない。
  - 未確認: WDK でのコンパイル、Erista 実機。Erista の MAX77621(0x1B)の自己診断は t214 版にもともと含まれていた。
  - Tegra210Sdhc（t210）側はこのゲートを使っていないので、ゲートの相手側は Erista ではまだいない。

## gpu/（まだ適用しない）
`TegraGpu` の core / GM20B共通の platform / host テストを t214 側に揃えた分。
- ホストテスト（gcc、mesa-switch-woa 2ba0c60）は全件 PASS。
- `tools/build.py` は mesa の厳密リビジョン固定をやめ、t214 と同じ祖先確認に変更（--mesa は mesa-switch-woa のチェックアウトが必要）。
- `t210_power.h` の `tg_gpu_power_io` に `release_pmic` を追加（t214 と同じ並び。Erista では呼ばれない）。
- t210 固有の power / clock / resources / pmu / acr / interrupt は変更していない。
- **windows/ 層は未移植のため、この分だけを適用すると Windows 側のビルドが壊れる**（コアの API に commit_guard 等が増えたため）。windows/ の移植と一緒に適用すること。
- 表示（panel/DC）、NVDEC、DVFS は未着手。
