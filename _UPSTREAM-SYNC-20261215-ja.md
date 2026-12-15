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
