# 2026-12-21: 基板初期化の後にドライバを接続し直してから起動メニューへ

順番: ドライバ接続 → 基板初期化 (UsbPowerAuditDxe) を待つ → **もう一度ドライバ接続** → ストレージ待ち → 起動メニュー

- `tools/bds_reconnect.py`(新規): PlatformBm.c の待ちの直後に `EfiBootManagerConnectAll ()` を足す。
- `build.sh`: 上を毎回適用する。
- 効くのは UsbPowerAuditDxe が入る構成 (`--woa` と、それを含むオプション)。既定の EHCI 構成と Lite では待ち自体が無いので動作は変わらない。
- 確認: `--woa`、`--erista-dock`、`--lite --lite-unbound` のビルドが通ることだけ。実機は未確認。
