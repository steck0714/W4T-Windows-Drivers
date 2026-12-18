# 上流の取り込み — 2026-12-18 (test ブランチ)

12-16 の取り込み(`2a29992`)以降に動いた上流を、各リポジトリを全ブランチ clone して照合した(hayato41200 の 53 ブランチを含む)。

## 動いていたもの
| 出典 | 内容 | W4T での扱い |
|---|---|---|
| DanilKhmyrov/windows-switch `7aa72c7`(#4、12-16 14:30 UTC) | swbatt: ログを `\SystemRoot` から求めたシステムボリュームに書く(`C:` は取れない時だけ)。`test_bridge.py` のモック CAR を配列にした | W4T の `windows-switch/swbatt/` と `drivers/t214-aula/drivers/SwitchBattery/src/swbatt.c`(クレジットブロックを除く)は、すでにこの版とバイト一致(SHA-256 `fb841328…a62553`)。`tests/test_bridge.py` も一致。**コードの変更は無し** |

## 変化なし(全ブランチ)
- hayato41200/Windows-for-Switch-Drivers: main `19e1826`(12-12)。12-15 以降に動いたブランチは無い。main に入っていないのは release-2026.12.12(7)・release-2026.12.11(2)・release-2026.12.4(1)のみで、12-15 の確認のまま。
- hayato41200/Windows-for-Switch: main `83a5d7d`(12-04)。他のブランチは全て main に含まれる。
- ruje0504-2/Windows-for-Switch-Drivers: 既定ブランチ `hdh001-winarm-bounded-write`。未マージは `sc7-test`(7)と `codex/sc7-neon-fixes`(3)のみ。12-10 の判断(取り込まない)のまま。
- ruje0504-2/windows-switch: 未マージは `fix/tsunami-oled-integration-20261201`(3)のみで、12-16 に取り込み済み。
- ruje0504-2/winx: 未マージは `sc7-test` `codex/sc7-neon-fixes` のみ(取り込まない)。ruje0504-2/mesa-switch-woa: 12-05 から変化なし。
- DanilKhmyrov/windows-switch: main `7aa72c7` のみ(上の 1 件)。

## 記録の追随(実施)
- `drivers/t214-aula/upstream-src/drivers/swbatt/swbatt.c` を `7aa72c7` の版に更新。
- `drivers/t214-aula/layout.json`: SwitchBattery の `upstream_sha256` を `fb841328…a62553` にし、「上流と意図して違う」記録(`w4t_modified_*`)を外した(W4T の版と上流が一致したため)。
- `tools/aula_layout.py --check`、`tools/check_aula_audit.py`、`tools/check_no_proprietary.py` を実行(いずれも 0 問題)。

## 未確認
WDK / ARM64 でのビルドと実機(取り込んだコードは無い)。
