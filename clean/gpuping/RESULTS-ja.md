# GpuPing 0.7 実機結果（Erista、2026-12-13 の記録）

生ログは `logs/20261213-erista/`。機体 1 台、各モードのログ 1 本ずつの結果です。

| モード | 結果 | 分かったこと |
|---|---|---|
| dry | CHECKS_PASSED | 条件確認のみ（何も書き換えない） |
| go | OK | 電源投入後に BOOT_0 = `0x12B000A1`（GM20B） |
| info | OK | PTOP（エンジン一覧）が読める。PMC_ENABLE = `0xC0012020` |
| falcon | OK | PMU Falcon で自作プログラムが動いた（D[4] = `0x68456543`） |
| dump | OK | PMC / PMU のレジスタを取得。FECS / GPCCS はエンジン無効のままなので `0xBADFxxxx` |
| fecs | FALCON_DID_NOT_RUN | FECS は動いた。GPCCS は全レジスタが `0xBADF3000`（届かない） |
| ring | OK | レジスタリング初期化後は FECS と GPCCS の**両方**で自作プログラムが動いた |

全モードで `restore from stage : 0x00000007` まで進み、`RESTORE_FAILED` は出ていません
（各レジスタが読み戻しで元の値になったという意味で、外部からの測定ではありません）。

## Falcon の容量（CAPS から計算: bits 8:0 と 17:9、256 バイト単位）
| Falcon | CAPS | IMEM | DMEM |
|---|---|---|---|
| PMU | `0x400CC060` | 24 KiB | 24 KiB |
| FECS | `0x20202060` | 24 KiB | 4 KiB |
| GPCCS | `0x20101838` | 14 KiB | 3 KiB |

## ここから言えること・言えないこと
- 言える: この機体では、署名なしの自作コードが PMU / FECS / GPCCS の Falcon で実行できた。
  GPCCS に届くには先にリング初期化（`privring.c`）が要る。
- **言えない**: 3D が使える。実行できたのは加算して停止するだけの 20 バイトのプログラムです。
  非セキュアのコードが、コンテキスト切り替えに必要な保護レジスタに触れるかは未確認です。
  Linux nouveau は GM20B の FECS を署名付きファーム（ACR）で起動します。

## 次の確認候補（未実装）
FECS / GPCCS の自作プログラムから、GR の内部レジスタを読み書きできるかを 1 個ずつ記録する。
読めれば自前のコンテキスト切り替えコードを検討でき、拒否されればファームなしの 3D はそこで止まります。
