# 上流同期 2026-12-29

## hayato41200
- Windows-for-Switch-Drivers `0b52aa8` → `3f88348`(2026.12.29)を `drivers/t210-icosa/` へ3方向マージ。README / README-ja は適用していない。
- 手で解消したのは SwitchBattery のみ: 上流の v11〜v14(1.0.0.14)を取り込み、W4T のスリープ停止・再開と、停止時に I2C ターゲットを閉じる処理は残した。
  自動マージで `ClassLock` が二重解放になっていた箇所も直した。
- UEFI 側(Windows-for-Switch R453H)はこのブランチの対象外。

## mesa-switch(Erista の TegraGpu)
- `build-erista-gpu.yml` の mesa を ruje0504-2/mesa-switch-woa から steck0714/mesa-switch `woa`(`tools/ci/mesa-erista.rev`)へ変更。
  TegraGpu のソースは引き続きこのリポジトリの `drivers/t210-icosa/drivers/TegraGpu`。Lite / 有機EL は変更なし。
- 内蔵画面版を追加し、`build/HAC-001/display-and-probe/` に置く(版指定なし = ページング専用。3D描画なし)。

## 未確認
- 実機。WDK ビルドは Actions の結果を見ること。
