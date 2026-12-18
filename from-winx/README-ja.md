# from-winx/ — steck0714/winx `usually` にあって、このブランチに無かったもの

元: steck0714/winx `usually` の `2a081e2`(2026-12-18 時点で取り込み)。元のパスのまま置いてある。
`build.sh` からは**使われない**(ビルドの動作は変わらない)。参照・個別利用のための置き場。

| パス | 中身 | メモ |
|---|---|---|
| `patches/atf/` | ATF(BL31)パッチ 6 本: PSCI/PMIC 電源、Windows シャットダウン、再起動エントリ、BL33 エントリ | この builder は BL31 を作らない。ATF のツリーに当てる別手順が要る。当たるかは未確認 |
| `patches/edk2/0001-XhciDxe-write-combined-DMA-buffers.patch` | XhciDxe の DMA バッファを write-combine に | **edk2-stable202611 に `git apply --check` で当たる**(確認済み)。`build.sh` には入れていない。入れると `XhciDxeTegra.efi` の動作が変わるので、実機で試してから |
| `patches/edk2/0002-BaseTools-guard-UINT8_MAX.patch` | BaseTools の UINT8_MAX の二重定義対策 | **edk2-stable202611 では当たらない**。上流に同じ `#ifndef UINT8_MAX` が既に入っているため不要 |
| `WindowsSetup/` | ログオン不具合の診断/修正、ドライバー棚卸しの PowerShell | |
| `LiteTouch/` | Lite のタッチ用キット(ini・スクリプト・テスト) | |
| `winpe/startnet.cmd`、`contingency/` | WinPE の起動スクリプトと EHCI の予備修正 | `extras/winpe/installer/` とは別物 |
| `tests/*.nsh` | UEFI Shell の実機テスト(winx / xusb / wifi) | |
| `Firmware/README.md` | XUSB ファームの置き方(古い記述) | 既定では埋め込まない方針(`build.sh`)と食い違う。履歴として残した |

入れなかったもの: `WindowsDrivers/`(W4T の `test` ブランチ側を使う)、`winx-display/`(hayato41200 の `SwitchDisplay` とほぼ同じ)、
事前ビルドの bl33 / `release/` / `archive/` のバイナリ、`efifs` サブモジュール。

確認したこと: 取り込んだ 42 ファイルにバイナリ・鍵は無い。edk2 パッチの 202611 への適用チェックのみ。
未確認: ATF パッチの適用、各スクリプトの動作(元のまま)。
