# TegraGpu の起動失敗ライブダンプ(2026-12-28〜29、Erista)

`WATCHDOG-*.dmp` 5 本の読み取り結果です。全部 bugcheck `0x1B0`(`VIDEO_MINIPORT_FAILED_LIVEDUMP`、理由 2 = StartDevice 失敗)。
ダンプ本体はカーネルメモリを含むので、リポジトリには入れていません。読み直しは `python3 tools/read_startup_livedump.py *.dmp`。

| ダンプ | 段階 | status |
|---|---|---|
| 1228-0915 | Resources | `0xC0000182` |
| 1228-0924 | Permit | `0xC00000A3` |
| 1228-1722 | Permit | `0xC00000A3` |
| 1228-2026 | Permit | `0xC00000A3` |
| 1229-1457 | Resources | `0xC0000182` |

- **Permit**: 起動許可がなく、ドライバが自分で止まっています(`native_start_test.c`)。今のソースでは `AllowNativeBoot` キーも一回券もない場合です。ハードの故障を示すものではありません。
- **Resources**: ACPI のリソース検査、LIC 窓の有無、コンテキストエンジンなどの初期化のどこかです。ダンプからはどれかは分かりません。
- Display A の資源(POST FB、`0x54200000`、割り込み 105)が無いだけでは、今の `resources.c` は `0xC0000182` を返しません(割り込み 2 本は通ります)。
- 今の `gpu0.asl.inc` には LIC 窓があります。上の 5 本より後の実機では、この版での確認はまだです。
- mesa-switch の `woa` は、失敗した行を `tegragpurender\Parameters\ResourceFailureLine` に残すようにしました(1 = LIC 窓なし、0 = この種類の失敗なし、他は `resources.c` の行番号)。
