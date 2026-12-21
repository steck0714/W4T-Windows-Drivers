# 2026-12-21: winx 4e1a8d8 でビルドが失敗する問題の修正

- 原因: winx 本体に `bds_reconnect.py` が足すのと同じ行が入り、パッチ 0008 / 0013 の「適用済み」判定が失敗。全パッチを当て直そうとして止まっていた。
- 修正: 判定用の作業コピーからだけ、その行を除いてから調べる (`build.sh`、`tools/bds_reconnect.py --remove`)。
- 確認: `./build.sh --win-landscape` が bl33.bin の生成まで完走。実機は未確認。他のオプションは未確認。
