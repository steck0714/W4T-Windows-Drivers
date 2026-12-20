# clean/ — ファームウェアなしで動かすための土台

方針: ファームウェアの塊（blob）を読み込まない。コードは再配布に問題のないものなら使う（NVIDIA 著作の GPL / MIT などを含む）。
`gpuping/` のビルドは EDK2 の MdePkg だけで完結する。由来とライセンスは `PROVENANCE-ja.md`。

## 何ができて、何ができないか
| 対象 | ファーム無し | 本線 |
|---|---|---|
| USB（EHCI, 0x7D000000） | 可（実機の USB キーボードで動作実績あり） | 既定の bl33（EhciDxeTegra）。Windows は標準 EHCI ドライバ（ACPI `PNP0D20`、実機未確認） |
| USB（XUSB / xHCI） | **不可**（内蔵マイコンがファームを実行して初めて xHCI になる） | 使わない（`--woa` を付けない） |
| 画面（ディスプレイコントローラ） | 可（UEFI の GOP で表示中） | そのまま |
| GPU の電源投入と応答確認 | 可（Erista 1 台で確認。`gpuping/RESULTS-ja.md`） | `gpuping/` |
| GPU の Falcon（PMU / FECS / GPCCS）で自作コード | 可（同上。GPCCS はリング初期化後） | `gpuping/` |
| GPU の 3D / 計算 | **未確定**（署名付きファームは同梱して配れない。自作コードでどこまで触れるかは未確認） | 対象外 |

XhciDxe（EDK2、BSD-2-Clause-Patent）自体はきれいですが、相手のコントローラがファーム無しでは応答しないため、XUSB は叩けません。
EHCI では USB 3 の速度は出ません（USB 2.0 まで）。

## GpuPing（実機手順）
コマンド・出力・確認状況の詳細は `gpuping/USAGE-ja.md`。
1. `GpuPing.efi` を FAT のドライブ直下に置き、UEFI Shell で実行（`fs0:` は置いたドライブに読み替え）。
2. まず引数なし: `GpuPing.efi` … 条件確認だけで、何も書き換えない。`CHECKS_PASSED` なら次へ。
3. `GpuPing.efi go` … GPU レールを入れ（電圧値は変えず、レールの CONTROL1/2 は既存ドライバと同じ値にする）、クロック・クランプ・リセットを操作して BOOT_0 を読み、全部戻す。
4. `\GpuPing.txt` を確認。期待値は BOOT_0 が `0x12b.....`（GM20B）。
5. `GpuPing.efi info` … 上に加えて、GPU 内のエンジン一覧を読む（読み取りのみ）。
6. `GpuPing.efi falcon` … 上に加えて、自作の小さなプログラムを GPU の PMU Falcon で実行する。
   `OUR PROGRAM RAN` が出れば、ベンダーのファームなしで Falcon にコードを実行させられたことになる（3D が使えるという意味ではない）。
7. `GpuPing.efi dump` … falcon に加えて、PMC と PMU / FECS / GPCCS Falcon のレジスタを記録する。
   プログラムメモリは読み出さない。数十秒かかることがある。
8. `GpuPing.efi fecs` … 描画側の Falcon（FECS、GPCCS）で同じ自作プログラムを試す。
9. `GpuPing.efi ring` … GPU 内部のレジスタ網を初期化してから `fecs` と同じことをする（GPCCS に届くかの確認）。
10. `GpuPing.efi mmio` … リング初期化後、FECS と GPCCS の自作プログラム（`falcon_mmio.asm`）から GPU のレジスタを
    読み書きし、CPU から直接読んだ値と並べて記録する。書き込みは作業用の CC_SCRATCH だけ。
12. `GpuPing.efi soc` … GPU に電源を入れず、描画まわりの SoC 側（電源パーティション、クロック / リセット、MC、Host1x、表示コントローラ A、DSI）を読み取りだけで記録する（0.9.1 で追加。実機は未実行）。
11. `GpuPing.efi survey` … リング初期化後、PTIMER（1 ms 空けて 2 回）、PRI リング、PBUS、PFB、LTC、PFIFO、PBDMA、PGRAPH、GPC0 を
    読み取りだけで走査する（0.9 で追加。実機は未実行）。`PMC_ENABLE` は最後に戻す。
   実行のたびにログは上書きされるので、次を実行する前に `\GpuPing.txt` を別名で控える。
- 途中で固まったら、ログの最後の行が固まった場所。本体の電源を切る（長押し）。
- `RESTORE_FAILED` が出た場合も電源を切る。
- **電源レールを操作するコードです。** 模擬ハードでしか試していないので、実行は自己責任で、充電器をつないで行ってください。

ビルド: Actions の `build-gpuping`（Artifacts の `gpuping`）、または `./build.sh` のあと `clean/gpuping/build.sh`（ホストテスト → AArch64 ビルド → QEMU で対象外機種の拒否を確認）。

## ライセンス上の注意（今の配布物について）
- `bl33.bin` には NVIDIA 著作（GPL-2.0 / 2.0+）のコードがすでに含まれます。一覧は `LICENSE-AUDIT-ja.md`。
  GPL の条件（ソース提供など）を守れば配布はできますが、「NVIDIA 由来ゼロ」ではありません。
- 既定の FSDRV は EfiFs のドライバ（GPL-3.0 以降）を GPL-2.0-only のコードと同じ bl33.bin に入れます。
  両立するかは法的な判断が必要です。配布版は `./build.sh --no-fsdrv` にすると避けられます。

## L4tIniFix(hekate の L4T 用 ini の rootdev 修正)
SD を区画し直したあと、`rootdev=mmcblk0pN` が古い番号のままになる問題を直す UEFI アプリ。`l4t-inifix/README.md` を参照。
ホストテストと QEMU(MBR / GPT / 論理区画)でのテストは `.github/workflows/l4t-inifix.yml` が実行する。**実機は未確認。**
