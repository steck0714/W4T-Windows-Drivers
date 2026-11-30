# hayato41200/Windows-for-Switch-Drivers の kits — 再配布用の写し(Erista / HAC-001)

上流: https://github.com/hayato41200/Windows-for-Switch-Drivers  固定コミット `974e76aa9416c94fd27cec1fef70f599726af424`(取得 2026-11-25)  ライセンス: **GPL-2.0**(`LICENSE` 同梱)。
`kits/` を上流のまま無改変で置いた(スクリプトと SD 用の `SDLOADAA64*.EFI`)。**CI は `drivers` `agent` `fwfetch` `test-signing` だけを入れ替えるので、このフォルダは上書きされない。**

- `.EFI` の対応ソース: `reference/hayato41200/Windows-for-Switch-Drivers/drivers/Tegra210Sdhc/loader/sd-acpi-chainloader.zig`(同コミット)。GPL-2.0 のバイナリとして配るときは、このリポジトリの該当コミットを一緒に提供する(`COPYING.md`)。
- 上流の `.cer` は `kits/` には**入れていない**(この `build/HAC-001/` の証明書は CI が作る `SwitchWOA-Test.cer` だけ。信頼する証明書を混ぜない)。上流の kits のスクリプトが `.cer` を探す場合は、こちらの `.cer` を同じ場所に置く。
- **例外: `drivers/`(ビルド済み SwitchDisplay 1.10.1 / SwitchGpu 0.15.2)。** CI が `switchdisplay` / `switchgpu` を作るまでの**つなぎ**として、hayato41200 のリリース `SwitchDrivers-2026.11.29` のファイルを無改変で置いた(GPL-2.0、ソースは `reference/hayato41200/` と `drivers/t210-icosa/drivers/SwitchDisplay` `SwitchGpu`)。署名は上流の証明書(`drivers/SwitchWOA-Test-hayato41200.cer`、SHA-1 拇印 `A9E1F054DFCC96F43010918892C3C30D5A522712`)で、**既定では信頼も導入もしない**。使うときだけ `Update-SwitchDrivers.ps1 -TrustHayato41200`。ビルドに同名の INF があれば上流のものは使われない。ハッシュは `drivers/SHA256SUMS.txt`。
- 実機での動作はこちらでは未確認。ファームウェア(NVIDIA / Broadcom)は含まれない。
- 全体のスナップショットは `reference/hayato41200/`。
