# WinxRemapFlt — Windows 側の WinxRemap（実機未確認）

`\switchroot\winx\windows\EFI` を持ち、直下に `\EFI` が無い FAT ボリュームで、`\EFI\...` を開く要求を
`\switchroot\winx\windows\EFI\...` に向けるファイルシステム・ミニフィルタです。

## FAT を壊さないための作り
- **名前だけを書き換えます。** セクタ、ディレクトリ項目、FAT の表には一切触れません。実際の読み書きは Windows の
  fastfat が本物のファイルに対して行います。
- 直下に本物の `\EFI` があるときや、確認に失敗したときは、そのボリュームには付きません。
- 制限: 直下の一覧に `EFI` は表示されません（パスを指定すれば開けます）。
- `\EFI` 経由の削除や上書きは本物のファイルに反映されます（同じファイルだからです）。

## 使い方
GitHub Actions の `build-winxremapflt` の成果物を展開し、SD を PC に挿して、管理者の PowerShell で実行します(成果物に `Install-To-E.cmd` / `Uninstall-From-E.cmd` も入っています。管理者で実行すると E: に入れます。別ドライブは引数で指定)。

    powershell -ExecutionPolicy Bypass -File .\Install-WinxRemapFlt.ps1 -Windows E:

導入前に SD 上の BCD を調べ、`testsigning Yes` でなければ何もせず止まります(無視する場合は `-Force`)。

起動しなくなった場合は、同じコマンドに `-Uninstall` を付けて外します。変更前の SYSTEM ハイブは
`SYSTEM.before-winxremap` として残ります。テスト署名なので、BCD の `testsigning Yes` が必要です。

## 確認できていること
パス判定のホストテストと、CI でのビルド、CI 上の仮のオフライン Windows への導入と削除だけです。
**ドライバはどの Windows でも読み込んで試していません。** フリーズがこれで直るかも未確認です。
