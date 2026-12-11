# 上流の再照合 — 2026-12-11 (test ブランチ)

## 上流の先頭(12-10 の取り込み時点から変化なし)
- hayato41200/Windows-for-Switch-Drivers: main da18c18(全ブランチ中で最新。main に無いコミットは release-2026.12.4 の 1 件のみ)
- hayato41200/Windows-for-Switch: main 83a5d7d
- ruje0504-2/Windows-for-Switch-Drivers: hdh001-winarm-bounded-write 88f80ab
- ruje0504-2/mesa-switch-woa: tgd3d-vulkan f5327b6(tools/ci/mesa-switch-woa.rev と一致)

## 取り込み漏れの修正(drivers/t210-icosa/kits)
_KEPT-LOCAL-FIXES.txt に載っているため、過去の同期で上流の更新が入っていなかった。3-way マージで追加し、
W4T の修正(%SystemDrive% のログなど)は残した。競合なし。

| ファイル | マージ基点 | 追加された内容 |
|---|---|---|
| Switch-Audio/Audio.ps1 | 88d527b | Check / TvTone / TvReset / TvOff / TvOn、ジャックと TV の状態表示。Check.cmd と Tv*.cmd の 5 本はこれが無いと失敗していた |
| Switch-Touch/Touch.ps1 | e6f0672 | Restart モード、Watch の追加カウンタ |
| Switch-Wlan/Wlan.ps1 | b1c593b | データパスのキュー状態表示(0.6.15) |

## 確認して変更しなかったもの
- t210-icosa のドライバ C ソースの差分は W4T の独自修正。上流にだけある行はすべて 10-31 以前のもの。
- t214-hoag は ruje の最新と一致(INF 2 本の W4T 注記行を除く)。
- Erista の TegraGpu は dvfs / platform_io / pmic / clock / dock を意図して独自のままにしている(ad4d06f、7cf4ee0)。

## 追加の対応(同日)
- external/mesa-switch-woa のヘッダ 3 本を、ピンの f5327b6 と同じ内容に更新した。
- windows-switch/ の swbatt / swhid に ruje0504-2/windows-switch の I2C5 修正(80dc6be、1e52b65、810ea37)を入れた。
  W4T の %SystemDrive% ログ出力は残した。競合なし。
- 上流の swbatt/tests/test_bridge.py を追加した。PLLP のモックが ULONG 1 個で、この環境の gcc では
  -Werror=array-bounds で止まるため、配列に直してある。2 件とも PASS(ホスト上の模擬)。
- PowerShell 7.4.6 の Parser で全 .ps1(366 本)を構文解析。エラーは tools/fwfetch/startup/FwFetchStartup.ps1 の
  171 行目($Profile: → ${Profile}:)のみで、修正した。build/*/fwfetch/ のコピー 3 本は手で直していない。

## 未確認
Windows PowerShell 5.1 での解析と実行、swbatt / swhid の WDK ビルド、実機。

## OLED(t214-aula)の swbatt / swhid(同日)
- 待ち時間切れの後に他のドライバのロックを解放していた問題があったため、上と同じ I2C5 修正 3 件を移した。
- ntifs.h を使うようになったので、tools/ci/drivers-t214-aula.json の swhid / swbatt から w4t_wdm_compat.h の
  強制インクルード(ntddk.h を先に取り込む)を外した。
- layout.json の w4t_modified_sha256 を更新。aula_layout --check と test_bridge.py(materialize した配置)は通過。
- 実機は未確認。
