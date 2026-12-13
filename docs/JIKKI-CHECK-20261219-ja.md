# 土曜(2026-12-19)の実機確認手順

## 用意するもの(PC)
| もの | 入手先(GitHub Actions) |
|---|---|
| `GpuPing.efi` 0.8 | `winx-test` の `build-gpuping` の成果物 `gpuping` |
| `WinxRemapFlt` 一式 | `test` の `build-winxremapflt` の成果物 `WinxRemapFlt`(**最新の実行**のもの) |
| `Collect-SwitchSD` | `test` の `tools/diag/`(`.cmd` と `.ps1` を同じフォルダに置く) |

## 順番
1. **(Switch 不要・いつでも可)** 前回フリーズした SD を PC に挿し、`Collect-SwitchSD.cmd` を管理者として実行 → できた zip を送る。
   これが「`WinxRemapFlt` を入れる前」の記録になります。
2. `GpuPing.efi` を SD に上書きし、UEFI シェルで `GpuPing.efi mmio` → `GpuPing.txt` を送る。固まったら電源長押し。
3. SD を PC に挿し、管理者で `Install-To-E.cmd`(Windows が E: でなければ引数で指定)。
   `testsigning is not on` で止まった場合は、表示された `bcdedit` のコマンドを実行してからやり直します。
4. Switch で winx から Windows を起動し、10 分待つ。
5. 固まっても進んでも、SD を PC に戻して `Collect-SwitchSD.cmd` → zip を送る。
6. 起動が前より手前で止まる(青い画面や `0xc0000428` など)場合は `Uninstall-From-E.cmd` で外し、画面の写真を送る。

## 分かっていないこと
`WinxRemapFlt` はまだどの Windows でも読み込んだことがありません。これでフリーズが直るかも分かりません。
1 と 5 の記録を比べて、どこまで進んだかを調べます。
