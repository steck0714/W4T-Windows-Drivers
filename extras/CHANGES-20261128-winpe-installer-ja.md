# WinX 更新（2026-11-28）— WinPE 手動インストーラー（新規ファイルのみ・削除なし）

基準: `steck0714/Winx` の既定ブランチ `afb24cf`。使い方: リポジトリのルートに展開してください。既存のファイルは変更していません（`winpe/startnet.cmd` もそのままです）。

## 新規
- `winpe/installer/Winx-Install.cmd` — WinPE 上の手動インストーラー（メニュー 1〜9、A、R、F、S）
- `winpe/installer/startnet-install.cmd` — `boot.wim` の `startnet.cmd` にする起動スクリプト
- `winpe/installer/winx-install.sample.ini` — 設定の見本
- `winpe/installer/Build-WinxPE.ps1` — PC 側で ARM64 WinPE を作る（ADK）
- `winpe/installer/.gitattributes` — `.cmd` / `.ps1` / `.ini` を CRLF に固定
- `docs/winpe-installer-ja.md` — 使い方、手打ちのコマンド、安全の決まり、未確認の点

## 確認できたこと / できていないこと
- OK: 呼び出し先ラベルの欠落 0、括弧の対応、ASCII のみ、CRLF（機械チェック）
- 未実行: Windows / WinPE での実行、`Build-WinxPE.ps1` の実行（PowerShell 構文の検査もできていない）、実機
- 未対応: パーティション作成、分割 WIM、Erista の ESP 経路の実機確認

## README への追記案（任意）
`Building and installing` の節に 1 行: `Manual WinPE installer: [docs/winpe-installer-ja.md](docs/winpe-installer-ja.md)`
