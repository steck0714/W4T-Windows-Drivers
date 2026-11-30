# t214(Lite) → t210(Erista) 移植 第2段階（2026-11-30）— **適用待ち（単体では適用不可）**

## 今回できたこと（TegraGpu: core / GM20B共通 platform / ホストテスト）
- `core/` を t214-hoag(ruje 2ba0c60 表示統合版)に揃えた（copy_stream, present_blit, present_halfturn, nvk_mme_programs 追加。commit_guard / TLB fault 経路）。
- GM20B共通の platform（frontend, gr, gr_context, gr_context_regs, gr_gating, mmu, acr, pmu, interrupt）を t214 版に揃えた。
- Erista固有（power / clock / resources）は触っていない。`t210_power.h` の `tg_gpu_power_io` に t214 と同じ位置の `release_pmic` を追加（Erista では NULL、呼ばない）。
- ホストテスト: `tools/run_host_tests_t210.sh`（gcc、`MESA=mesa-switch-woa` のチェックアウトが必要）で core + 17 件 全 PASS。

## 注意（Windows層は未コンパイル）
- `windows/` 層は旧版のまま。新 core でも `TG_GPU_COMMAND_BYTES` は残っているが、QMD 領域が加わり値が大きくなった（旧: CAPTURE 末尾まで → 新: +QMD 64KiB）。`context.c` `internal_va.c` `work_queue.c` はこの値で確保・ページ表を組むため、WDK でのビルドと実機で要確認。WDK/clang-cl が無い環境で作ったので Windows 層は未コンパイル。
- 本家の windows/ は 87 ファイルで、MAX77812 を SwitchFan 経由で扱う前提（`pmic.h` の IOCTL、DVFS ポリシー語、レール引き継ぎ）。Erista は MAX77621(I2C5 0x1C)+ MAX77620 GPIO6 を直接扱う別設計。

## 第3段階で決めること（実機・ACPIの確認が要る）
1. 電源/レール: Erista の SwitchFan 側に同じブリッジを作るか、既存の直接 I2C を残すか。
2. NVDEC: t214 は B01 の「ファームが電源投入済み」を借りる。Erista は PMC パーティション(NVDEC id25/NVJPG id26)の電源投入・clamp解除・リセットと T210 の SLCG/MBIST 回避策を自前で行う必要がある（L4T powergate-t21x.c / hekate を参照）。
3. 表示(DC/panel): `T214_GPU_POST_FB_BASE 0xF5A00000` 等は HDH-001 の Hekate 実測値。Erista の FB アドレス・DC 割込み・ACPI 資源は未確認。
4. DVFS: `t214_emc_gpu_floor.h` は B01 用の表。Erista(T210)用の gpu dvfs 表を L4T から作る。
