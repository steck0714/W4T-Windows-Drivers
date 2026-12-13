# Collect-SwitchSD — フリーズしたときの記録を SD から集める

Switch で Windows が固まったら、電源を切って SD を PC に挿し、`Collect-SwitchSD.cmd` を**右クリック → 管理者として実行**します
(Windows が E: でなければ、管理者の PowerShell で `.\Collect-SwitchSD.ps1 -Windows F:`)。
デスクトップに `SwitchSD-日時.zip` ができるので、それを送ってください。

- SD は読むだけです。レジストリとイベントログは PC の一時フォルダにコピーしてから開き、コピーは zip に入れません。
- 入るもの: 最後に書かれたファイルの一覧、ブートログ、setupapi ログ、ミニダンプ、BCD の内容、起動時に読むドライバの一覧、
  直近のイベント。**PC 名やドライブ名、操作の記録が含まれることがあります。** 送る前に `summary.txt` を確認してください。
- Switch の時計はずれていることがあります。時刻より順番を見ます。
