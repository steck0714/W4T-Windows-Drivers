# 由来の記録（clean/）

## 方針（2026-12-13 に緩和）
- **再配布に問題のないコードは、NVIDIA 著作でも使ってよい**（GPL / MIT / BSD などのソース）。そのライセンスの条件は守る。
- 再配布できないもの、条件がこのプロジェクト（Windows 向け）と合わないものは入れない。
- NVIDIA のファームウェア（XUSB / GM20B の blob）は入れない。`LICENCE.nvidia` の 2.1.2 は、OSI 承認ライセンスで
  配布される OS で使う場合に限って再配布を認めているため（確認したのは NetBSD に収録された写し
  https://nxr.netbsd.org/xref/src/external/nvidia-firmware/tegra/dist/LICENCE.nvidia?a=true 。
  linux-firmware 側の記載は直接確認していない。法的な助言ではない）。

## gpuping/ の由来とライセンス
電源投入の順序を、このリポジトリの `test` ブランチにある `TegraGpu/platform/t210_power.c`（GPL-2.0-only。
hekate / Switchroot nvgpu に基づくと記載）に合わせたので、`gpuping/` の C ソースは **GPL-2.0-only** にしています。
コードは AI（Claude）が書きました。

| 事実 | 値 | 根拠 |
|---|---|---|
| HIDREV の位置と T210 の値 | 0x70000804, 0x2110 系 | 実機ログ、`t210_power.c` |
| 起動時の GPU の状態 | CAR X bit24 がリセット中、PMC 0x7000E6D4 = 1 | GpuProbe 1.1 ログ（2026-12-12） |
| GPU レール | I2C5 0x1C, ID1=0x12, VOUT=0x3F（停止、1.0 V）、DVS=0xBF | 同上 |
| レールの EN ピン | MAX77620 GPIO6（0x3C の reg 0x3C）、有効化は 0x09 | 実機ログ、`t210_power.c` |
| レール使用中の CONTROL1/2 | 0xB0 / 0xC1 | `t210_power.c`、hekate `max7762x` |
| CAR のレジスタ、PLLP_OUT5=0x02070000、クランプ、リセット解除の順序 | | `t210_power.c` と照合 |
| I2C コントローラの通常モード、CONFIG_LOAD | | hekate `bdk/soc/i2c.c` と照合 |
| GPU の BOOT_0（BAR0 + 0） | GM20B は 0x12B で始まる | envytools の PMC.ID という AI の知識（実機で `0x12B000A1` を確認、`gpuping/RESULTS-ja.md`） |

照合は「既存コードと一致する」ことの確認です。`GpuPing` 0.7 の実機結果は `gpuping/RESULTS-ja.md`（Erista 1 台）。

## 使用している第三者のコード
| ファイル | 由来 | ライセンス |
|---|---|---|
| `gpuping/privring.c` | Linux nouveau `subdev/privring/gk20a.c` のレジスタ書き込み順（Copyright (c) 2014, NVIDIA CORPORATION） | MIT（全文はファイル冒頭。配布物にもこの表示を添える） |

`gpuping/falcon_mmio.asm` は自作。MMIO 窓（+0x728/+0x72c/+0x730）の使い方は nouveau `gr/fuc/com.fuc`、
`macros.fuc`（Red Hat、MIT）を読んで確認した。コードは写していない。

方針（2026-12-13 確定）: 再配布できるものは使ってよい。再配布できないものは使わない。

## GpuPing 0.3 の追加分（info / falcon）
| 事実 | 根拠 |
|---|---|
| PMU Falcon の位置 0x10a000、CODE / DATA ポート、CAPS2 の版番号、UC_CTRL | envytools `rnndb/falcon.xml`、`docs/hw/falcon`（解析による文書） |
| PMC_ENABLE 0x200 の bit13 = PMU | envytools `rnndb/bus/pmc.xml` |
| エンジン一覧 0x22700 | nouveau `subdev/top/gk104.c`（Red Hat、MIT） |
| プログラムの読み込みと開始の手順 | nouveau `falcon/gm200.c`（Red Hat、MIT）、`falcon/v1.c` を読んで確認。コードは写していない |
| テストプログラム | `gpuping/falcon_ping.asm`（自作）。envyas で組み立て、envydis で逆アセンブルして確認 |

## GpuPing 0.9.12 の追加分(dma)
| 事実 | 根拠 |
|---|---|
| PMU のインスタンスブロック結び付け(`0x480`、`0x090` bit16、FBIF `0xe00`〜`0xe10`)と状態の読み方(`0x200` / `0x20c`) | nouveau `subdev/pmu/gm200.c`(Red Hat、MIT) |
| 結び付け後の確認応答(`0x004` bit3、`0x058` bit1)と ITFEN `0x048` | nouveau `falcon/gm200.c`(Red Hat、MIT) |
| インスタンスブロックの `0x200`〜`0x20c`(ページディレクトリと上限) | nouveau `subdev/mmu/vmmgf100.c`(Red Hat、MIT) |
| 転送コマンドのビット | nouveau `falcon/ga102.c`(Red Hat、MIT)。新しい世代向けの記述で、GM20B で同じかは実機未確認 |

コードは写していない(レジスタの位置と順序のみ)。

NVIDIA のファームウェアは使いません。PRI リングの初期化（nouveau では NVIDIA 著作のファイルにある）は入れていないので、
PMU のレジスタが `0xbadf....` と読める場合は、それが原因の可能性があります。

## 実機の結果（2026-12-13、GpuPing 0.5）
BOOT_0 = 0x12B000A1。PMU Falcon は版 5、コード 24KiB、データ 24KiB。自作の `falcon_ping.asm` が動作し、
期待値 0x68456543 を返した。エンジン一覧は GR（0x400000）と CE2（0x106000）。


## 2026-12-20 GpuPing 0.9.3: Linux 由来の情報（コードは取り込んでいない）
- `soc` の電源パーティション番号・CAR のクロック / リセットのビット・Host1x のレジスタ位置は、Linux カーネル（GPL-2.0）の `tegra210.dtsi`（resets の番号）、`drivers/gpu/host1x/dev.c`（host1x05 の `sync_offset = 0x2100`）、`hw/hw_host1x05_sync.h`、`hw/channel_hw.c`（チャンネル間隔 `0x4000`）を読んで確認した**アドレスと番号の事実だけ**。ソースのコピーはなく、`gpuping.c` に書いたのは自前のコード（GPL-2.0-only）。
- `privring.c` は従来どおり nouveau gk20a 由来（MIT、NVIDIA の表示を `THIRD-PARTY.txt` に保存）。
- 法的判断ではない。GpuPing 以外（bl33 全体、EDK2、hekate など）の再配布可否は `LICENSE-AUDIT-ja.md` の範囲で、まだ全部は見ていない。

## 2026-12-26 GpuPing 0.9.9: nv モード
`gpuping.c` の `nv_regs[]` はレジスタのアドレスだけを Linux nouveau(`drivers/gpu/drm/nouveau/nvkm`)で確認した一覧です。コードは取り込んでいません。
