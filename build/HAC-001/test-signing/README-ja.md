# test-signing — テスト署名キット（全型番共通）

`build/<型番>/test-signing/` に入る。**HAC-001 / HAC-001-01 / HDH-001 / HEG-001 のどれでも同じ**手順。

| ファイル | 用途 |
|---|---|
| `SwitchWOA-Test.cer` | そのビルドの署名に使った公開証明書（秘密鍵ではない）。`.sys` / `.cat` と**同じ実行で作ったもの**だけが一致する |
| `Install-TestSigning.cmd` | Switch の Windows で管理者実行。`.cer` を Root と TrustedPublisher に入れ、`testsigning on`。再起動が要る |
| `Stage0-SwitchSetup.ps1` | 本体。`-Mode Prepare` / `Status`（BCD がシステムストアでない場合の修復つき） |
| `Set-SwitchTestSigning.ps1` | PC に SD を挿して、SD の BCD に直接 `testsigning` を入れる（Switch 側で `bcdedit` が開けないとき） |

## 注意
- 署名用 PFX を GitHub のシークレット（`SWOA_PFX_BASE64` / `SWOA_PFX_PASSWORD`）に入れると毎回同じ証明書になり、`.cer` を入れ直さずに済む。入れない場合は**実行ごとに別の証明書**なので、必ずその実行の `.cer` を使う。
- HAC-001-01（Iowa）はドライバ一式が無いので `.cer` は入らない（スクリプトだけ）。
- 実機での確認は済んでいない。

## 更新（アップデート）
新しいビルドを入れるときは、管理者の PowerShell で `Update-SwitchDrivers.ps1` を実行する（証明書の手作業は不要）。
- そのビルドの `SwitchWOA-Test.cer` が未信頼なら自動で信頼（Root と TrustedPublisher）に追加する。固定の証明書（シークレット `SWOA_PFX_BASE64`、作り方は `make-signing-cert.yml`）で作ったビルドなら、毎回同じ `.cer` なので何も起きない。
- 全 INF を `pnputil /add-driver … /install` で入れる。Windows は DriverVer が高いときだけ置き換えるので、CI は毎回 DriverVer を増やして入れる（`tools/ci/stamp_driver_ver.py`）。
- `-CheckOnly` で入れずに一覧だけ見られる。ログ: `%ProgramData%\W4T\logs\update-drivers.log`。再起動で新しいドライバが読み込まれる。
- ファームウェアは更新に含まれない（fwfetch の起動時タスクが保つ）。
- テスト署名自体が未設定なら先に `Install-TestSigning.cmd` を一度実行して再起動する。

### 複数の証明書・インストール順・確認表示
- 信頼するのは、そのビルドの `SwitchWOA-Test.cer` に加えて、**同じビルドの `drivers\<kit>\` 内の `.cer`**(TegraGpu は別の CI ジョブで署名するため、別の `.cer` が入る)。入れた証明書は拇印つきでログに出る。
- インストール順: `tegra210gpio` → `tegra210i2c` → `nvtsdhc` → その他 → `switchdisplay` → `switchgpu` → `tegragpu*`。
- `switchwprobe.inf` と `switchwlan.inf` はどちらも `ACPI\SWOA0D01` を取り合うので、`switchwlan.inf` があるときは `switchwprobe.inf` を**入れない**(入れたいときは `-IncludeWifiProbe`)。
- 最後に Windows が見ている `ACPI\SWOA*` / `ACPI\NVDA*` デバイスを一覧する(`code=0` が正常、`52` は署名が未信頼、`28` はドライバなし、`10` は起動失敗)。GPU ノードが `SWOA0F01`(switchgpu)か `SWOA0F02`(tegragpu)か、どちらも無いか、ディスプレイノード `SWOA0E01` があるかも出る。
- **署名は 1 つ:** `build/` のドライバーは、CI が 1 枚の証明書でまとめて署名する(拇印は `build/SIGNING.txt`)。以前つなぎで置いていた hayato41200 のビルド済み Display / GPU(別の証明書)は削除したので、`-TrustHayato41200` は不要。

## Windows の設定(どちらも管理者として 1 回実行)

- `SetButtons-LikeSwitch.cmd`: 電源ボタンの単発 = スリープ、3 秒の長押し = シャットダウン。
- `Set-JapaneseKeyboard.cmd`: キーボードを日本語 106/109 配列にする(半角/全角で IME を切り替えられる)。実行後に再起動。`us` を付けると英語 101/102 配列に戻る。
- `Collect-SwitchLogs.cmd`: ドライバーのログ、デバイスの状態(問題コード)、バッテリー、ドライバーの設定値をデスクトップの `SwitchLogs-日時.zip` にまとめる(読むだけ)。不具合を調べるときはこの zip を使う。ログには Bluetooth の機器アドレスなどが入ることがあるので、公開の場には貼らない。

## TegraGPU(Erista、実験用)

- ドライバー `tegragpurender` は、サービスのキーに `AllowNativeBoot` が無いと起動しない(コード 43)。INF と `Update-SwitchDrivers.ps1` はこのキーを作らない。入れた後に `TegraGpu-Enable.cmd` を管理者で実行して再起動する。`TegraGpu-Enable.cmd off` で戻る。
- 有効にした後で起動できなくなったときは、SD を PC に挿して管理者のコマンドプロンプトで(SD の Windows が `E:` の場合):
  `reg load HKLM\sw E:\Windows\System32\config\SYSTEM` → `reg delete HKLM\sw\ControlSet001\Services\tegragpurender\AllowNativeBoot /f` → `reg unload HKLM\sw`
- `build/` の TegraGPU には 3D の DLL が無い(`tegragpuno3d.dll` だけ)。このパッケージだけでは描画は CPU で行われる。3D を試すには steck0714/mesa-switch(woa)の CI「Erista 3D driver only」の artifact `erista-3d` を使う。
