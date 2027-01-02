# GpuPing 0.9.19 仕様書（コマンドと出力の読み方）

Erista（HAC-001）の GPU（GM20B）に電源を入れ、確認し、全部元に戻す UEFI アプリです。ファームウェアの塊は使いません。
実装は `gpuping.c`（本体）、`privring.c`（PRI リング初期化）、`GpuPing.c`（UEFI 側: I2C5・ログ・引数）。
**電源レールを操作します。** 実機の確認は Erista 1 台のみ。充電器をつないで、自己責任で実行してください。

## 1. 起動
UEFI Shell で、`GpuPing.efi` を置いた FAT ドライブから実行（`fs0:` は読み替え）。

    fs0:\> GpuPing.efi            （引数なし = dry）
    fs0:\> GpuPing.efi go
    fs0:\> GpuPing.efi survey

- 全モードをまとめて実行するには、`startup.nsh` を `GpuPing.efi` と同じ SD のルートに置いて UEFI Shell を起動する（QEMU の Shell で動作確認、実機は未実行）。未実行のモードほど後ろ。固まったら電源を切って起動し直すと、ログがあるモードを飛ばして次へ進む。やり直すときは `startup.nsh clean`。
- 引数は空白区切りの単語。複数書いた場合は下の表で**上にあるモードが優先**されます。
- ログは起動したボリュームの `\GpuPing.txt`。**実行のたびに消して作り直す**ので、同じ内容を `\GpuPing-<mode>.txt`（引数なしは `-dry`）にも書き、こちらは別モードを実行しても残る（同じモードの再実行では作り直す）。1 行書くたびに flush するため、固まっても最後の行が残ります。
- 画面にも同じ内容が出ます。出力形式は 1 行 `項目名 : 0x値`（値は 8 桁 16 進）。

## 2. モード一覧
優先順（上が強い）。「含む」は、そのモードがそれ以前の段階をすべて実行するという意味です。

| 引数 | 何をするか | 書き込み（電源操作以外） | 実機結果 |
|---|---|---|---|
| `dma` | ring の後、自分の RAM に作ったインスタンスブロックを PMU Falcon に結び付け、RAM→DMEM、成功したら DMEM→RAM を 256 バイトずつ DMA(`dma.c`、0.9.12) | `PMC_ELPG_ENABLE`(`0x20c`)の XBAR / PFB / HUB(戻す、0.9.14)、`PMC_ENABLE` の PMU ビット、PMU の ITFEN / FBIF / インスタンスブロック / DMA / DMEM(エンジンのリセットで戻す)、`0x1700`(戻す)、自分の RAM ページ | **未実行** |
| `repeat` | `go`(電源投入 → BOOT_0 → 復元)を 1 回の起動で 10 回続ける。OK でない回があればそこで止まる(0.9.11) | `go` と同じ | OK（12/27、10 回） |
| `soc` | **GPU に電源を入れずに**、描画まわりの SoC 側（電源パーティション、CAR のクロック / リセット、メモリコントローラ、Host1x、表示コントローラ A / B、DSI / DSI-B、VIC、NVDEC、NVJPG、SOR0 / SOR1。0.9.3 で B 以降を追加）を読み取りだけで記録。電源・クロックが入っていない / リセット中のユニットは読まずに状態だけ記録する | なし（書き込みゼロ） | 0.9.1 は Host1x の連続読みで固まった（12/20）。**0.9.2 は完走**（Host1x は状態のみ、表示 / DSI は 1 レジスタごとにログ） |
| `mc` | GPU を起こして ring 初期化後、MC のエラー記録を残して消し、PRAMIN 窓から RAM を数語読んで記録の変化を見る。`MC_INTSTATUS` の消去と `BAR0_WINDOW` 以外は書かない | OK（12/25、0.9.5。12/26、0.9.10） |
| `survey` | ring の後、`survey_blocks[]` の領域を読み取りで走査。PTIMER を 1 ms 空けて 2 回読む | PMC_ENABLE の PFIFO / GR / CE2 ビット、BAR0 窓 `0x1700`（終了時に復元）、PRAMIN 経由で自分の RAM ページへ 16 語 | OK（2026-12-19、0.9） |
| `mmio` | ring の後、FECS / GPCCS の自作プログラム（`falcon_mmio.asm`）に GPU レジスタを読み書きさせ、CPU の直接読み値と並べて記録 | CC_SCRATCH（`0x409800` `0x502800` `0x41a800`）のみ | OK（2026-12-19、0.9） |
| `ring` | PRI リング初期化 → `fecs` と同じ | リング関連（`privring.c`） | OK（12/13, 12/19） |
| `fecs` | info の後、FECS と GPCCS で自作プログラム（加算して停止、20 バイト） | GR ビット（復元）、各 Falcon の IMEM / DMEM | FECS 動作・GPCCS は届かず（`FALCON_DID_NOT_RUN`） |
| `dump` | falcon の後、PMC / PMU / FECS / GPCCS のレジスタを記録（プログラムメモリは読まない。数十秒かかる） | PMU ビット（復元） | OK |
| `falcon` | info の後、PMU Falcon で自作プログラム | PMU ビット（復元）、PMU の IMEM / DMEM | OK |
| `info` | go の後、PMC_ENABLE と PTOP（エンジン一覧）を読む | なし | OK |
| `go` | 電源投入 → BOOT_0 読み出し → 全部戻す | なし | OK（`0x12B000A1`） |
| (なし) | 条件確認のみ。何も書き換えない | なし | CHECKS_PASSED |

### `pramin`（0.9.10、12/26 に実機で 8 ページすべて 16/16）
`GpuPing.efi pramin`。DRAM の固定アドレス 14 か所（空いていない所は飛ばす）に 64 KiB のページを取り、PRAMIN 窓から非コヒーレント / コヒーレントで 16 語ずつ読みます。非コヒーレントで 16 語とも一致したページだけ、GPU から 16 語書いて CPU から確かめます。最初にメモリマップもログに出します。12/25 の `0.9.6c`（バイナリパッチ版）と同じ手順を書き直したものです。

### `nv`（0.9.9、12/26 に実機で完走）
`GpuPing.efi nv`（ほかのモードの語は付けない）。リング初期化のあと、Linux nouveau が GM20B / GK20A で直接使うレジスタ（`gpuping.c` の `nv_regs[]`）を 1 つずつ読みます。必要なエンジンだけ `PMC_ENABLE` を立て、最後に戻します。固まったら最後の `nv: reading` の行が場所です。

### `pmu`（0.9.8、12/26 に実機で完走）
`GpuPing.efi pmu`（ほかのモードの語は付けない）。GPU に電源を入れた直後、何も読み込む前の PMU Falcon の DMA 関係レジスタを 2 回読みます（`pmu.c`）。
書き込みは `PMC_ENABLE` の PMU ビット（戻す）だけで、読むのは `dump` が実機で読んだ範囲です。
末尾に IMEM / DMEM の大きさと、「インスタンスブロックが必須か」「物理アドレスの DMA が許可されているか」を出します。

### `dma`(0.9.19、実機は未実行)

0.9.19 では、両方の経路で転送前に LTC の設定、FB / LTC のクロックゲーティング停止、FB MMU デバッグ用ページの指定、PMU のクロックゲーティング停止を行います。
1 回の実行で、仮想アドレス → 物理アドレスの順に、それぞれ GPU の電源を入れ直して試します。`dma: route` が 1 なら仮想、0 なら物理です。固まった場合は、最後の行と `GpuPing-dma.txt` を保存してください。
`GpuPing.efi dma`(ほかのモードの語は付けない)。DRAM の固定アドレスのページを `pramin` と同じ方法で確保し、GPU が 16 語とも読めたページだけを使います。
ログの見方:

| 行 | 意味 |
|---|---|
| `dma: bind state register` | 状態(bit 14:12)が 5 → 0 と進めば結び付け成功。`bind not acknowledged` なら DMA はしない |
| `dma: DMATRFCMD after` | bit1 が 1 なら転送は終了(idle) |
| `dma: RAM -> DMEM words matching` | 64(`0x40`)なら読み込み成功。このときだけ逆方向を試す |
| `dma: DMEM -> RAM words matching` | 64 なら書き戻し成功 |
| `dma: stuck, …` | 転送が idle にならなかった時だけ出る、読み取りのみの状態記録(0.9.15) |
| `dma: MC INTSTATUS` | 0 以外ならメモリコントローラがエラーを記録した |
| `dma: MMU fault units` / `dma: fault …` | 0 以外なら GPU の MMU まで要求が届いて、そこで弾かれた(アドレスと理由) |
| `diff: register` / `before` / `after` | 最初の転送の前後で変わったレジスタ |

手順は Linux nouveau(MIT)を読んで合わせたもので、ファームウェアもプログラムも読み込みません。固まった場合は電源を切ってください。

## 3. 実行前の確認（満たさないと何も書き換えずに終了）
| 条件 | 満たさない時の RESULT |
|---|---|
| HIDREV の `& 0xfff0` が `0x2110`（T210） | `WRONG_SOC` |
| GPU がリセット中かつクランプ済み（他が使っていない） | `GPU_NOT_IDLE` |
| I2C5 のクロックが有効 | `I2C5_CLOCK_OFF` |
| MAX77621（`0x1c`）の ID1 が `0x12`、VOUT のイネーブルが切れていて電圧コードが 0.95〜1.00 V（`0x37`〜`0x3f`）、MAX77620 の AME_GPIO bit6 が 0、GPIO6 が出力 High ではない | `PMIC_MISMATCH` |

## 4. 電源手順と復元（go 以降）
手順 1〜8 は各行の「前」にログへ出ます（固まった場所の特定用）。

1. レール CONTROL1/2 を既存ドライバと同じ値にする　2. 電圧スロット 2 つにイネーブルを立てる　3. GPIO6 を High にする
4. PLLP_OUT5 を 204 MHz に　5. GPU クロックを入れる　6. リセットを掛けたままクランプを外す　7. ゲートクロックを止めてリセット解除
8. BOOT_0（`0x57000000`）を読む（**ここで固まったら GPU が応答していない**）

復元はクランプ → リセット → クロック → PLLP_OUT5 → GPIO6 → レール設定の順。各レジスタが**読み戻しで元の値**になったことだけを確認しています（外部測定ではない）。
`restore from stage : 0x00000007` が出れば最後まで進んでいます。

## 5. RESULT と終了コード
| RESULT | 意味 | 終了 |
|---|---|---|
| `OK` | 指定したモードを最後まで実行 | 成功 |
| `CHECKS_PASSED (dry run)` | dry で条件を満たした | 成功 |
| `WRONG_SOC` / `GPU_NOT_IDLE` / `I2C5_CLOCK_OFF` / `PMIC_MISMATCH` | 3 章の条件を満たさず、書き込みなしで終了 | エラー |
| `WRITE_FAILED` | 書いた値が読み戻せない（その後復元） | エラー |
| `NO_ANSWER` | BOOT_0 が `0` か `0xFFFFFFFF` | エラー |
| `FALCON_DID_NOT_RUN` | 電源と BOOT_0 は成功、自作プログラムが答えを出さなかった | エラー |
| `RESTORE_FAILED (power off now)` | 復元できなかった。**すぐ本体の電源を切る** | エラー |

固まった場合は、ログの最後の行がその場所です。電源ボタン長押しで落とします。

## 6. ログの読み方
- BOOT_0 `0x12B000A1` = GM20B、リビジョン A1。
- `PTOP index/value` は PTOP のうち 0 以外の項目。
- `falcon CAPS` から IMEM / DMEM の容量が出る（bits 8:0 と 17:9、256 バイト単位）。PMU 24/24 KiB、FECS 24/4 KiB、GPCCS 14/3 KiB（0.7 / 0.8 の実機値）。
- `OUR PROGRAM RAN : 0x68456543` = 自作プログラムが `0x11112222 + 0x57344321` を計算して書き戻した。
- 読み出し値の `0xBAD00200`（PMC の未実装）、`0xBADF1200`（FECS）、`0xBADF3000`（GPCCS / GPC 側）は、読み出しがエラーで返った印。
  意味は実機の挙動と nouveau の記述からの**推測**（未実装 / エンジン無効 / 経路未初期化）。`error reads in block` はそのブロックのエラー数。
- `mmio` の 1 レジスタぶんの出力: `mmio read register` / `mmio WRITE register`、`falcon got`（Falcon 経由の値）、`MMIO_CTRL after`（窓の最終状態）、`host now reads`（CPU の直接読み値）。
  Falcon 経由と直接読みが一致するか、`MMIO_CTRL` の bit31（保留）が残らないか、で判断する。末尾の `CAPS read by the program` と `by the host` の一致が窓のアドレッシング自己確認。
- `survey` は各ブロックの先頭アドレスを `scan ...` の行で先に出す。`PTIMER TIME_0 delta` が 0 以外なら GPU 側のクロックが動いている。

## 7. 領域を足すには（`survey` / `mmio` / `soc`）
- `soc`: `gpuping.c` の `soc_units[]` に 1 行（名前、ベースアドレス、長さ、電源パーティション番号、CAR のクロック / リセットのオフセットとビット）。表示の行は `soc: CAR bank` の見出し（L / H / U / V / W / X / Y）の次の 2 行がクロック有効とリセットの値。
- `survey`: `gpuping.c` の `survey_blocks[]` に 1 行（`{ 名前, BOOT_0 からのオフセット, 長さ, 必要な PMC_ENABLE ビット }`）。固まる可能性があるものは末尾へ。
- `mmio`: `fecs_ops[]` / `gpccs_ops[]` に `{ オフセット, 0 }`（書き込みは `| MMIO_WRITE` と値。CC_SCRATCH 以外には書かないこと）。
- 足したらホストテスト `clean/gpuping/build.sh`（または `gcc ... test_gpuping.c`）を通す。テストのモデルは未知の領域を拒否するので、`lenient` の扱いも確認する。

## 8. 確認状況チェックリスト
実機は Erista 1 台、各モード 1 本ずつ。ホストテストは模擬ハードで、実機の挙動の証明ではありません。

### 確認済み（12/13 と 12/19 で再現）
- [x] go: 電源投入、BOOT_0 = `0x12B000A1`、復元（読み戻しベース）
- [x] info: PTOP が読める、PMC_ENABLE = `0xC0012020`
- [x] PMU / FECS / GPCCS で自作コードが走る（GPCCS はリング初期化後）
- [x] 未実装 / 無効の読み出しはバスを止めずにエラー値で返る（dump）

### 未確認（次に実機で取るもの）
- [x] `soc`（0.9.2）: 表示コントローラ A と DSI の 1 レジスタごとの読みは固まらず完走（12/20 夜）。各値の意味の照合は未了。電源 / クロック / リセットの表のビット位置は Linux の記述に基づく。
    なお電源ゲートとクロックの値自体は読めた（12/20: DIS / DISB / SOR / VIC / NVDEC / NVJPG / VENC は ON、3D は OFF）
- [ ] Host1x のレジスタ領域（`0x50000000` の先頭から連続では読めない）の正しい読み方。Linux の host1x の `reg` と各ブロックのオフセットを確認してから
- [x] 0.9.1 で足した survey / mmio の項目（12/20）: PTIMER の刻みは約 614 MHz、PBDMA・PFB MMU・TPC1・PGRAPH 周辺は読める、mmio の窓とホストの照合は一致
- [ ] PTIMER の刻み（約 614 MHz、19.2 MHz × 32 と近い）が本当か（ARM の汎用タイマーとの比較）と、ns に直す比率設定
- [x] `mmio`: FECS / GPCCS から GR レジスタを読み書きできる（GR の外は Falcon 経由だと `0xBADF1100`）
- [x] `survey`: PTIMER は進む、PGRAPH / GPC0 / TPC0 は読める、PFIFO は有効にすると一部読める、固まらない。PFB / MC / CE / FBPA は `0xBADF1100` のまま
- [x] 同じ手順の繰り返し実行（`repeat`、0.9.11。12/27 に 1 回の起動で 10 回、値も毎回同じ）
- [ ] 電源・充電状態を変えた場合
- [ ] 電圧スロット（1.0 V / 1.1 V が環境で異なったという記録がある）の違いでの結果
- [ ] Mariko（T210B01）と Lite（T214）: 今は `WRONG_SOC` で拒否される前提。実機未確認
- [ ] 復元後の電源レールを外部測定で確認（今は読み戻しだけ）
- [ ] UEFI のフルビルドと QEMU の拒否確認（Actions の `build-gpuping`）。この環境では未実施

### 次に調べたい候補（未実装・未試験）
- [ ] PFB / コピーエンジン / FBPA が全て `0xBADF1100` の理由（有効化ビット、クロック、MC 側の設定）。フレームバッファ側が読めないままだと、メモリを使う段階に進めない
- [x] PRAMIN 窓の設定と書き込み → 読み戻し（12/26、`pramin`。GpuPing が確保したページのみ）
- [ ] 保護レジスタ（コンテキスト切り替え用）への書き込みが FECS / GPCCS から通るか（読み取りだけでは分からない）
- [ ] PTIMER の tick 幅の校正（ARM の汎用タイマーとの比較）、PCLOCK（`0x137004` ほか）と GPU クロックの関係
- [ ] SCTL = `0x00003000`（全 Falcon で同じ）の意味と、保護モード（署名付きファーム）に入れるか。観測だけで、解釈は未確認
- [ ] インスタンスブロックを作る試験(`dma` モード、0.9.12。ホストテストと CI のみで実機は未実行)。成功すれば MMU、FIFO、DMA 経由の Falcon ロードへ進める
- [ ] 割り込み: GPU の IRQ 番号（Linux の gk20a は 2 本）と、ACPI の `SWITCH_ERISTA_GPU_IRQ`（現在 off、未試験）との整合
- [ ] GPU クロック（PLLG）と DVFS、PTHERM の温度・保護の読み出し
- [ ] クロック / 電源ゲートを切り替えながらの再入（スリープ復帰を想定）
- [ ] Windows 起動後に GPU ドライバ（W4T）と GpuPing の観測値を突き合わせる

## 9. 関連ファイル
`RESULTS-ja.md`（実機結果）、`logs/`（生ログ、日付ごと）、`../PROVENANCE-ja.md`（由来）、`THIRD-PARTY.txt`、`falcon_ping.asm` / `falcon_mmio.asm`（Falcon プログラム）、`test_gpuping.c`（ホストテスト）。
- [ ] `soc`（0.9.3 で追加。12/25: DC-B・DSI-B・VIC・NVDEC・NVJPG はゲートで飛ばされ、SOR0 は最初のレジスタで固まったので 0.9.4 で状態のみ）: 表示コントローラ B、DSI-B、VIC、NVDEC、NVJPG、SOR0 / SOR1。電源パーティションと CAR のビット（DC-B L26、DSIB U18、VIC V18、SOR0 V22、SOR1 V23、NVDEC W2、NVJPG W3）は記憶に基づくもので未確認。ゲートが OFF なら読まずに状態だけ記録される。固まったら最後の `soc: reading` が位置。
- [ ] `survey`（0.9.3 で追加）: GPC0 の `0x500400` `0x502000` `0x502400`、TPC0 の `0x504400`。
- [ ] Host1x の同期レジスタ 9 か所の単独読み（0.9.3）。チャンネル領域（`0x50000000`〜）は読まない。
- [ ] `survey`（2026-12-22 追加）: CE2（`0x106000`、PMC_ENABLE bit 21）、`0x405000` `0x410000` `0x501000` `0x503000`、Falcon 候補の制御レジスタ、PRAMIN 窓の読み取り試験。`survey` の書き込みは PMC_ENABLE に加えて CE2 ビットと `0x1700`（どちらも復元）。固まったら最後の `scan` / `probe: reading` / `pramin: reading` の行が位置。
- [x] `mc`（0.9.5）: 12/25 と 12/26 に実行。結果は `RESULTS-ja.md`。
- [ ] 実行順は `soc`（Host1x の単独読み）→ `survey` → `mmio`。`survey` は PTIMER 校正、PRAMIN の書き込み方向（自分のページのみ）、CE0 / CE1 / CE2 の確認を含む。
