# GitHub Actions でドライバ入りの Windows ISO を作る（build-winx-iso）

**状態: 実行していない。** ワークフローとスクリプトは書いただけで、GitHub の runner でも Windows でも動かしていない。

## 使い方

GitHub の Actions で **build-winx-iso** を選び、「Run workflow」で次を選ぶ。

| 入力 | 選べるもの | 意味 |
| --- | --- | --- |
| model | all / HAC-001 / HAC-001-01 / HDH-001 / HEG-001 | どの機種のドライバを入れるか。all は機種ごとに ISO を作る |
| windows | all / 21H2 / 22H2 / 23H2 | Windows 11 ARM64 のバージョン（ビルド 22000 / 22621 / 22631）。24H2 以降は Switch の CPU で起動しないので選べない |
| edition | professional / core | UUP dump のエディション |
| language | en-us など | UUP dump の言語 |
| driver_ref | 既定 test | ドライバ（build/<機種>/）のあるブランチかタグ |
| force_unsigned | 既定オン | テスト署名のドライバを入れるための dism /ForceUnsigned |
| skip_boot_wim | 既定オフ | オンなら boot.wim にはドライバを入れない |
| uup_id / iso_url | 空 | UUP dump のビルド ID、または自分が使ってよい ARM64 ISO の直リンク。windows を 1 つに絞ったときだけ使える |
| keep_days | 3 | 成果物を残す日数 |

機種 × バージョンの数だけジョブが走る（all × all なら 12 個。1 つにつきダウンロードだけで数 GB）。

## 何が入るか

- ドライバ: 選んだ機種の `build/<機種>/drivers` にある .inf すべて（再帰）。これは build-all-drivers が commit したもの。無ければ先にそちらを実行する
- 証明書: `build/<機種>/SwitchWOA-Test.cer`（公開証明書）を Trusted Root と Trusted Publishers に入れる
- 入れる先: install.wim と、boot.wim の 2 つのイメージ（WinPE と Setup）

## 出てくるもの

成果物（artifact）`winx-iso-<機種>-<バージョン>` に、`Winx-<機種>-<バージョン>-<ビルド>.iso` と、中の `…-install.wim` が入る。Microsoft のイメージを含むので、**Release には載せず、成果物のまま使う**（リポジトリのメンバーだけが取れる）。Switch は ISO を直接起動しないので、WinX の WinPE インストーラーには install.wim を渡す。

## Windows の取得元

既定は UUP dump（Microsoft の更新サーバーから runner の中で ISO を組み立てる）。リポジトリに Microsoft のファイルは入らない。UUP dump が使えない・別のビルドを使いたいときは、uup_id か iso_url を渡す。

## 未確認

- UUP dump の API とダウンロードのスクリプトの動き（応答の形、最後の pause、必要な空き容量）
- ADK のダウンロードリンク（fwlink 2196127）と、runner に oscdimg が入ること
- x64 の runner で ARM64 の WIM をマウントして、ドライバ・証明書を入れること
- 作った image の Switch での起動。機種ごとに実機で確かめる
