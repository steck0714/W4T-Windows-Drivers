# 更新 2026-12-07（steck0714/W4T-Windows-Drivers `winx-test` e159ead との差分だけ）

最新 winx-test (1c59a38) の上に載せた変更。既存の 0003（SwitchArchTimerLib）の後ろに 0004 として追加。

## 1. `map` が「No mapping found.」になる件 → 初期型(Erista)でSDドライバが即終了していた
原因（コードの読み取り + hekate/edk2 の実ソースとの照合。**実機では未確認**）:
- `Drivers/SdMmcDxe/SdMmc.c` の `SdMmcDxeInitialize()` 冒頭が、`(HIDREV & 0xFFF0) != 0x2120`（= Tegra210B01 以外）なら
  `EFI_UNSUPPORTED` で即 return する作りだった。初期型 Switch (Erista, T210) の HIDREV は `0x211x` なので、
  ログも出さず BlockIo を1つも登録せずに終わる。→ UEFI Shell の `map` が空になる（ShellPkg Map.c の「No mapping found.」はこの状態で出る）。
- この SdMmcDxe は hekate の SDMMC1 初期化を **T210B01 の分岐だけ** 移植したもので、tap/trim/VREF/ピン設定が Lite・有機EL 用の値だった。
- 上流 winx も同じゲートなので、「SD が map に見えた」という上流の実機報告は Lite/有機EL 側のものと考えられる。

修正（`patches/0004-sdmmc-erista-support.patch`。build.sh が自動で当てる）:
- HIDREV を `SdSocConfigFromHidRev()`（新規 `SdMmcSoc.h`、MMIO なし）で判定: chip 0x21 かつ major 1 → Erista、major 2 以上 → T210B01（hekate の hw_get_chip_id と同じ規則）。
- Erista 用に hekate `sdmmc_driver.c` の T210 分岐を移植（SDMMC1・3.3V）:
  tap 4 / trim 2 / VREF_SEL 7 / autocal オフセット pd=-3,pu=0 / 較正失敗時のパッド値 0xC0C /
  CLK は pull-down・Schmitt なし / LDO2 投入後に PADCTRL のスルーコード 0x5 を設定 /
  **periodic_calibration**（Erista のみ。カードクロックを有効にするたびにパッドの自動較正を再実行）。
  T210B01 側の値は従来と同じ（ホストテストで確認）。
- 起動時診断ログに `[SDDIAG] HIDREV=… -> 0 = T210/Erista, 1 = T210B01` を追加。

確認したこと / していないこと:
- `Tools/host-tests/sdmmc-soc`（`bash run.sh`、gcc のみ）: 仮想 HIDREV で判定とパラメータを検証（Erista / B01 / 非対応SoC）。
- build.sh と同じ手順（取得 → パッチ0001-0003 → 202611 移行 → ビルド → bl33.bin）で、ビルドと bl33 の静的検証 (`make-bl33.py --verify`) は通る。
- **QEMU では確認できていない**: このSoC固有のSDコントローラ (0x700B0000) 等が QEMU に無く、`SdMmcDxe` の初期化まで到達しないため。
- **実機未確認**。Erista で SD が見えるか、カード初期化まで進むか（`[SDDIAG]` のログ）は実機で。
  periodic_calibration は hekate の `_sdmmc_card_clock_enable()` 相当（`tegra_mmc_change_clock()` でSDクロック有効化の直前に autocal）を移植。
  hekate の powersave（アイドル時にSDクロックを止め、コマンドごとに再較正）に当たる処理は、このドライバがクロックを常時オンにしているので対象外。

実機で `map` が空のままなら、Shell で `drivers`（SdMmcDxe の有無）、`dh -p BlockIo`、起動時に出る `[SDDIAG]` 行を教えてください。

## 2. タッチ後にマウスカーソルが残る/戻る問題（MouseCursorDxe）— 前回分
- ConSplitterDxe の仮想 ConIn ハンドルはデバイスパスが無く `IsTouchPointerHandle()` をすり抜け、
  タッチの相対移動が「マウス入力」として入り `HideForTouch()` 後すぐ再表示される、というのが有力原因（実機未確認）。
- 修正: `PollMouse()` で `Handles[I] == gST->ConsoleInHandle` を飛ばす（`patches/0001-…patch` と snapshot の `MouseCursorDxe.c`）。
- ホストテスト `Tools/host-tests/mousecursor` を現ドライバに合わせて修復し、HideForTouch と ConSplitter ハンドルのテストを追加
  （修正の2行を外すとテストが落ちることを確認済み。モック上の確認）。
