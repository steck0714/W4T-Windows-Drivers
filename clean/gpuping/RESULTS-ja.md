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

## 2026-12-19 の再取得（GpuPing 0.8、同じ Erista 機体）
生ログは `logs/20261219-erista/`（12/13 とは別日の記録として残しています）。7 モード（dry / go / info / falcon / dump / fecs / ring）を実行。
- RESULT、`BOOT_0 = 0x12B000A1`、PTOP の 6 項目、PMC_ENABLE、各 Falcon の CAPS / SCTL / UC_CTRL、`OUR PROGRAM RAN`（D[4] = `0x68456543`）は 12/13 と同じ。
- fecs は GPCCS が `0xBADF3000`、ring ではリング初期化後に GPCCS も動く、という違いも同じ再現。
- dump の差は PMU Falcon の一部レジスタ（`+0x02c` `+0x030` `+0x5c8` `+0xe30` `+0xe38` `+0xeb0` `+0xeb8`）のみ。
- この日の分で **mmio は未取得**（ログにある `mmio` は dry の案内文だけ）。
- dump の読み取りで分かること: PMC ブロックは存在するレジスタ以外が `0xBAD00200`（未実装）で、広く読んでもバスは固まらない。
  FECS / GPCCS ブロックが `0xBADF1200` / `0xBADF3000` なのは、dump が PMC_ENABLE を戻した後（GR 無効）に読むため。

## GpuPing 0.9 で足したもの（実機は未実行）
既存のモードは変えていません。
- `mmio` の読み取り対象を追加: PTIMER（`0x009400` / `0x009410`）、PMC_ENABLE（`0x000200`）、PGRAPH の `0x400100` / `0x400500`、GPCCS 側にも PTIMER。
  書き込みは従来どおり CC_SCRATCH のみ。
- 新モード `survey`（読み取りのみ）: リング初期化の後、次を記録する。各 256 バイトの先頭アドレスを先にログに出すので、固まった場合は場所が分かる。
  - CAR（RST_X / CLK_ENB_X / PLLP_OUT5）、PMC のクランプ、MC フラッシュ制御の現在値
  - **PTIMER を 1 ms 空けて 2 回**読み、`TIME_0 delta` が 0 でなければ GPU 側のクロックが動いている
  - PRI リング（`0x120000` / `0x122000`）、PBUS、PFB / MC、LTC、PFIFO（エンジン無効 → 有効の両方）、PBDMA
  - グラフィックスを有効にした状態の PGRAPH（`0x400000`）と GPC0（`0x500000`）
  - `PMC_ENABLE` は最後に元へ戻す
  - 走査先は `gpuping.c` の `survey_blocks[]` 表にまとめた。見たい領域は 1 行足すだけ（名前・BOOT_0 からのオフセット・長さ・必要な PMC_ENABLE ビット）。
    追加分: PTHERM（`0x20000`）、PFUSE（`0x21000`、読み取りのみ）、PCLOCK / PLL（`0x137000`）、PRAMIN 窓（`0x700000`）、GPC ブロードキャスト（`0x418000`）、GPC0 TPC0（`0x504000`）、
    コピーエンジン 0（`0x104000`）、FBPA（`0x9a0000`）。最後の 2 つは有効化ビットが未確認なので、固まっても前の結果が残るよう末尾に置いた。
- ホストテストは 47 ケース PASS（模擬ハードのため、実機の挙動の証明ではない）。

次に実機で取るもの: `mmio`、`survey`（見たいのは `PTIMER delta`、PGRAPH / GPC0 が `0xBADF` のままか、PFIFO 有効化で読めるか）。
