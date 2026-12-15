# 上流の再照合 — 2026-12-15 (test ブランチ)

結論: 先頭が 12-11 の再照合から動いていたのは hayato41200 の 12-11〜12-12 の更新だけで、その内容は 12-13 の取り込みですでに入っていた。ドライバのコードの変更は無い。

## 上流の先頭
- hayato41200/Windows-for-Switch-Drivers: main 19e1826(12-12)。12-11 の時点(da18c18)からの差分 28 ファイルを、W4T の drivers/t210-icosa に 3-way で当て直して確認した。
  SDH0 の固定ディスク化(SDH0.asl / SDH0-Test.asl / sd-acpi-chainloader.zig)、switchfan 1.0.0.4 / 1.0.0.5、switchcpu 1.0.0.6、SwitchCenter 0.12.0 / 0.13.0、kits/Switch-CpuClock/dvfs は、
  W4T のクレジットブロックと %SystemDrive% のログ以外は上流と一致していて、変更は発生しなかった。
- hayato41200/Windows-for-Switch(UEFI/DSDT): main 83a5d7d(12-04)から変化なし。
- ruje0504-2/Windows-for-Switch-Drivers: hdh001-winarm-bounded-write 88f80ab(12-05)から変化なし。sc7-neon-fixes / sc7-test は 12-10 の判断のまま取り込まない。
- ruje0504-2/mesa-switch-woa: f5327b6(12-05)から変化なし。ruje0504-2/winx、steck0714/winx(usually 2a081e2)も変化なし。
- DanilKhmyrov/windows-switch: main 29ac2fc(12-03)。swbatt / swhid の \KernelObjects 修正(fd60253)は windows-switch/ と t214-aula に入っている。

## 範囲外だったもの
- GTDT の Always-on(R448)は UEFI 側の変更。winx-test ブランチに patch 0026 として入れた。
- DanilKhmyrov の UEFI SD 修正(31aaf8a)は winx-test で確認。あちらは get_timer() がマイクロ秒だったための不具合で、W4T の winx はミリ秒のため対象外。

## 未確認
WDK / ARM64 でのビルドと実機。

## 全ブランチの再確認(同日 23:50、各上流を全ブランチ clone して確認)
- hayato41200/Windows-for-Switch-Drivers(53 ブランチ): main に入っていないのは release-2026.12.12(7)、release-2026.12.11(2)、release-2026.12.4(1)のみ。
  いずれも main の変更の cherry-pick で、コードは main と同一。差は release/notes/2026.12.11.md の文言だけで、リリース側は公開前の下書き。
  W4T には公開版(main 側)が入っているため変更なし。release-2026.12.4 は SwitchCenter 0.11.1 までの古い系列。
- hayato41200/Windows-for-Switch(12 ブランチ): main 83a5d7d。他は全て main に含まれる。
- ruje0504-2/Windows-for-Switch-Drivers(7)・ruje0504-2/winx(7): sc7-test と codex/sc7-neon-fixes 以外は既定ブランチに含まれる(取り込まない方針は 12-10 のまま)。
- ruje0504-2/mesa-switch-woa(2): main(11-22)は診断用 PowerShell(tegra-x1-wddm/tools)のみで、ドライバ本体ではない。W4T のピン(tgd3d-vulkan f5327b6)は変更なし。
- steck0714/winx(6)・DanilKhmyrov/windows-switch(1): 12-12 の時点から変化なし(別ブランチは全て usually に含まれる)。

## 参考: hekate への要望(CTCaer/hekate#1321)の回答
- ベアメタルで動く NTFS フォーマッタは無いので、パーティションを切る方法としては L4T 側のパーティションを直すのが現実的。
- L4T が起動しなくなるのは、(1) 間違ったパーティションを NTFS にした(1 番目は FAT32 か exFAT が必須)、
  (2) その後ろのパーティション番号が変わったのに ini を直していない、のどちらか。
