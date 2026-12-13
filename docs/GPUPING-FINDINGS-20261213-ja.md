# GpuPing 0.7 の実機結果をドライバへ反映(Erista, 2026-12-13)

## 実機で分かったこと(ログ7本、`clean/gpuping/logs/20261213-erista/`)
| 項目 | 結果 |
|---|---|
| 電源投入(MAX77621 + GPIO6 → PLLP_OUT5 204 MHz → クロック → リセット/クランプ解除) | BOOT_0 = `0x12B000A1`(GM20B)。`t210_power.c` の順序と一致し、手順の変更は不要 |
| PMU Falcon | 自作20バイトのプログラムが動いた |
| FECS のみ有効(リング初期化なし) | FECS は動く。**GPCCS は全レジスタ `0xBADF3000`** → FALCON_DID_NOT_RUN |
| リング初期化後 | FECS と GPCCS の**両方**で動いた |

つまり GPC 側(GPCCS・GR・LTC の一部)に届くには、PRIレジスタリングの起動が必須です。

## ドライバの差分(`platform/t210_frontend.c`)
旧 `tg_gpu_frontend_start` は `0x12004c=4` と `0x122204=2` を書くだけでした。GpuPing で動いた手順(nouveau `gk20a_privring_init_privring_ring()` と同じ)に合わせました。

1. `0x137250`(gpc2clk_out)の下位6bit(バイパス分周)をクリア。GPCPLL は `tg_gpu_clock_start` で後から立ち上げるので、この時点ではバイパス中
2. PMC_ENABLE(`0x200`)の bit5(PRIV_RING)を落として 20 µs 待ち、戻す
3. `0x12004c=4`(列挙して起動)、`0x122204=2`、`0x122204` を読み戻す
4. 駅のタイムアウトを延長: `0x122354` / `0x128328` / `0x124320` = `0x800`(旧コードは前2つを GR コンテキスト段階まで書かず、FBP は書いていなかった)
5. 100 µs 待つ(テストモックの「delay ≤ 20 µs」制約に合わせ 20 µs × 5)

バスが死んでいる(全bit 1)場合は書き込まずに従来どおり `finish()` が PRI fault として報告します。

## 確認したこと
- `tests/test_frontend.c` に追加: PMC bit5 のトグル後にだけリング起動を書くこと、タイムアウト3箇所、`0x137250` 下位6bitのクリア(GpuPing で読めた実値 `0xC0012020` / `0x8110003F` を使用)。**旧コードでは新しいテストが失敗する**ことを確認
- gcc で host テスト 10 本 PASS(frontend / power / clock / channel / gr-boot / gr-context / interrupt / tlb / acr-boot / pmu-boot)
- `tools/check_acpi_resources.py`: GPU0 ノードと `t210_resources.h` が一致
- `tools/check_dsdt_compile.py`(iasl): 3 構成 PASS
- `winx-test` の snapshot DSDT に `apply_gpu_patch.py` を当て、`SWITCH_ERISTA_GPU`(IRQ あり/なし)で iasl コンパイル成功(0 Errors)

## 未確認(ここでは確認できない)
- WDK でのビルド、Windows 上でのドライバ実行、実機でのこの変更後の動作(GpuPing で動いたのは単体ツール上の同じ手順であり、ドライバ内ではまだ動かしていません)
- IRQ(`SWITCH_ERISTA_GPU_IRQ`)は未試験のため off のまま

## bl33 / ACPI について
`winx-test` ブランチの bl33 は、`./build.sh --erista-gpu` で `ACPI\SWOA0F02`(GPU0)が DSDT に入り、GPU ハンドオフ(リセット+クランプ状態で Windows へ渡す)も有効になります。実機の GpuPing 結果と矛盾する点は見つからなかったため、ACPI・bl33 側の変更はありません。`--erista-gpu` を付けずに作った bl33 には GPU ノードが入りません。

## 「Windows で GPU が使える」までに残るもの
- ファーム(GR 3 + ACR 6)は再配布不可。自分の SD から作った zip を CI の `FW_BUNDLE_URL` に設定が必要
- `TegraGpu` は probe(KMDF)で、表示ミニポートでも Vulkan ICD でもない(`docs/ERISTA-GPU-CHECK-ja.md`)。画面表示は SwitchDisplay が担当
- GpuPing は署名なしの20バイトを FECS/GPCCS で動かしただけで、3D ができる証明ではない
