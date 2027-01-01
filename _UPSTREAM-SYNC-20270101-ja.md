# 上流同期 2027-01-01

## hayato41200
- Windows-for-Switch-Drivers `f8e0703`(2026.12.31)まで `drivers/t210-icosa/` を3方向で合わせた。競合なし。README / README-ja は適用していない。
- ドライバ本体(SwitchGpu / Display / Battery / CpuClock / Render)は test に反映済みだった。今回の追加は SwitchCenter / SwitchPatcher、
  mesa パッチと buildenv、CpuClock の電源確認キット、リリースノート。
- UEFI(Windows-for-Switch)は対象外。

## TegraGpu
- mesa-switch `woa` の Erista 版にだけあった変更を取り込んだ: XBAR / L2 / PFB / HUB の有効化、リソース確認の失敗行の記録、
  ネイティブ版のスリープ時停止と再開、build.py の修正。
- `tools/ci/mesa-erista.rev` を `woa` の先頭へ更新。NVK 側は Windows の Turing 未満で descriptor buffer を隠し、
  ストライド0の DrawAuto を無視する(どちらも hayato41200 が GM20B 実機で GR 停止を確認したもの)。

## 移していないもの
- hayato41200 の NVK の「ルート表を描画ごとに書き出して c[0] に結び付ける」対策。TegraGpu で必要かは実機の結果次第。
- 新しいイメージでの L2 の書き戻しと破棄。TegraGpu のコマンド検査が MEM_OP を拒否する。
- FUSE クロックの有効化。今の ACPI に CAR の該当レジスタがない。

## 未確認
- 実機。ホストテストはサニタイザーなしで実行した。WDK ビルドは Actions の結果を見ること。
