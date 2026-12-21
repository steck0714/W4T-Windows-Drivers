# 2026-12-21 の修正(GpuPing / TegraGpu / SwitchGpu と照合)

ホスト上の検査のみ。**Windows 実機では未検証**。

## 直したこと
- S1: Erista 実機で BOOT_0=0x12B000A1 が読めた順序に変更(PLLP_OUT5 204 MHz、ゲートクロックを止めてリセット解除、100 us 待ち)。
- S1: 起動直後は GPU レール(MAX77621)が切れているため、レールを確認できないときは何も書かずに停止(`J_S1_RAIL_UNKNOWN`)。
- S1: すでに通電中の GPU はリセットしない。終了時はクランプ、リセット、クロック、PLLP_OUT5 の順で戻す。
- S3: `USE_PLL` なしならバイパスクロックのまま通過。
- S4: priv ring 初期化を実装(nouveau gk20a、GpuPing privring.c、MIT)。
- S4: S1 が自分で通電していない GPU では priv ring に書かず停止(`J_S4_NOT_OURS`)。
- `win/kernel32.def`: `ExpandEnvironmentStringsA` の欠落を追加(`gm20bctl.exe` がリンクできなかった)。

## まだ無いもの
- レール投入(I2C5 の MAX77621 / MAX77620 GPIO6)。このドライバ単体では GPU の電源は入らない。
  `Flags` の 0x20 は、本当にレールが入っていると分かる場合だけ立てる。切れた状態で BOOT_0 を読むと固まる可能性がある。
- HIDREV による T210 の確認、MC フラッシュ解除、GPCPLL、S5 以降。

## ライセンス
`core/stage1_power.c` は GPL-2.0-only の GpuPing / TegraGpu の手順に合わせたため GPL-2.0-only に変更。
これをリンクした `gm20b.sys` は GPL-2.0 の条件で配布する。`stage4_priv.c` は MIT。
