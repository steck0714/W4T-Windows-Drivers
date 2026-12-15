# 更新 2026-12-15（`winx-test` ブランチ）

## GTDT のタイマーを Always-on 対応にした（patch 0026）
- 出典: hayato41200/Windows-for-Switch の R448H（896c3ed、2026-11-26）。
- 内容: `AcpiTables/Gtdt.aslc` の `GTDT_GTIMER_FLAGS` に `EFI_ACPI_6_2_GTDT_TIMER_FLAG_ALWAYS_ON_CAPABILITY` を追加。
- 理由: これが無いと、画面オフ中に Windows が頼れるタイマーを見つけられず、別の割り込み（電源ボタン）まで眠り続ける。
  上流の実機では 10 秒の待ちが R447H で 332.7 秒、R448H で 10.0〜13.1 秒だった。
- 反映先: `patches/0026-gtdt-always-on.patch` と `snapshot/NintendoSwitchPkg/AcpiTables/Gtdt.aslc`。
- 未確認: ビルド、実機。

## 確認して変更しなかったもの
- DanilKhmyrov/windows-switch 31aaf8a（SD の読み出しタイムアウトが 8 ms だった件）: あちらの `get_timer()` はマイクロ秒だったが、
  この tree の `Include/Shim/TimerLib.h` はミリ秒で数えるため、`8000UL` は 8 秒。同じ不具合は無い。
  sdretry / sddma / sdpool / sdpio / sdvendor / sdpowercycle 等の追加の頑健化は、この tree の 0010・0016・0021〜0024 と
  重なるため、実機で再現するまで取り込まない。
- hayato41200/Windows-for-Switch main 83a5d7d: GTDT 以外の UEFI 変更は DisplayPort Alt Mode（dpalt 系）で、このブランチの対象外。
- steck0714/winx usually 2a081e2 は前回から変化なし。ruje0504-2/winx の各ブランチにも 12-05 以降の更新なし。
