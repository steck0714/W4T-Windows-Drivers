# 更新 2026-12-16（`winx-test` ブランチ）

コードの変更は無い。12-15 に「ビルド未確認」だった patch 0026(GTDT Always-on)のビルド確認と、上流の再確認の記録。

## ビルド確認
- `ba68caf` の tree でオプションなしの `./build.sh` を実行し、`out/bl33.bin`(1048576 B)まで通った。`make-bl33.py --verify` も OK(静的検査のみ)。
- sha256: `f4dc135bbee331af4bc05478cecf423d18f6967c7cb086083f21917e0629bc13`(ビルド日などで変わりうる)
- ビルドした tree の `Gtdt.aslc` に `EFI_ACPI_6_2_GTDT_TIMER_FLAG_ALWAYS_ON_CAPABILITY` が入っていることを確認した。
- 未確認: QEMU、実機、`--woa` 等のオプション付きビルド。

## 上流
- hayato41200 ×2、ruje0504-2(winx / Windows-for-Switch-Drivers / windows-switch / mesa-switch-woa / turbo-switch-vulkan)、DanilKhmyrov/windows-switch を全ブランチ clone して確認。この builder に入れるものは無かった。
- DanilKhmyrov `31aaf8a` の SD 修正は OLED 用の別系統の UEFI パッチ列で、`test` ブランチの `drivers/t214-aula/upstream-src/` に入れた。
  この tree の `get_timer()` はミリ秒(`Include/Shim/TimerLib.h`)なので、あちらの「8 ms タイムアウト」の不具合は無い。
