# acpi/

SoC(`t210` / `t214`)で分け、その下をコードネームで分ける。

| フォルダ | 型番 |
|---|---|
| `t210/icosa/` | HAC-001(Erista)。Erista 用の追加ノード(`*.asl.inc`)と適用スクリプトもここ |
| `t214/iowa/` | HAC-001-01 |
| `t214/hoag/` | HDH-001(Lite) |
| `t214/aula/` | HEG-001(有機EL)。DanilKhmyrov 版。`ruje/` は ruje0504-2/winx 版 |

`Dsdt.winx-usually.asl` は型番共通の基準 DSDT(INF の HWID の照合用)。

このブランチの `acpi/` は `test` ブランチからの写しで、参照用。ファームウェアのビルド(`build.sh`)はここを読まず、毎回取得する NintendoSwitchPkg の ASL を使う。`snapshot/` はビルドが読んだファイルの写しで、ビルドの入力ではない。
`icosa` / `iowa` / `hoag` / `aula/ruje` は `tools/gen_model_acpi.py` で生成する。
