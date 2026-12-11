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
- external/mesa-switch-woa のヘッダ 3 本(windows/pmic.h、gpu_pmic.h、emc_gpu_vote.h)はピンの f5327b6 より古い。
  CI はこのディレクトリを削除して取り直すのでビルドには影響しない。未更新。
- windows-switch/ の swbatt / swhid には ruje0504-2/windows-switch の I2C5 修正(80dc6be、1e52b65、810ea37)が無い。未更新。

## 未確認
PowerShell の構文チェックと実行、実機。.cmd が呼ぶ -Mode と ValidateSet の一致は確認した。
