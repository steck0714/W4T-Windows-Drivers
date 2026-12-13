# testブランチ用(基準 720e10b)
- `overlay/` を同じパスで上書き(GitHub Webなら Add files via upload)
- または `git apply patches/0001-tegragpu-t210-privring-init-from-gpuping.patch`
変更: TegraGpu `t210_frontend.c`(PRIリング起動をGpuPingで動いた手順に)、`test_frontend.c`、`docs/GPUPING-FINDINGS-20261213-ja.md`
未確認: WDKビルド、実機でのドライバ内動作
