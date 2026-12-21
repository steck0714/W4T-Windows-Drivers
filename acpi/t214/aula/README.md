# ACPI: T214 / Aula（有機EL、HEG-001）

`Dsdt.asl` は、動作報告がある **DanilKhmyrov/windows-switch** 版の DSDT を、パッチではなく完全なソースで書き出したもの。

- 土台: [imbushuo/NintendoSwitchPkg](https://github.com/imbushuo/NintendoSwitchPkg) `09c3ade486aa76b53557d930ed291760cea41cb0`
- 適用: `test` ブランチの `drivers/t214-aula/upstream-src/patches/` をファイル名順に(`*-cleanonly` を除く。`WIN11=1 GPUTEST=1 GPUDISPLAY=1`、AArch64 に相当)。手での編集はしていない。
- DSDT を変えるパッチ: `zsdhost`、`zzzztouchacpi`、`nouart`、`cca`、`wifi`、`bluetooth`、`audio`、`usb`、`gpu-gputestonly`、`gpudisplay-gpudisplayonly`
- `*.aslc` と `Platform.h` は同じ土台のもの(パッチでの変更なし)。
- ライセンス: 各ファイル先頭の表示(BSD)を保持。パッチ分は上流の GPL-2.0。詳細は `test` ブランチの `drivers/t214-aula/NOTICE.md` と `LICENSE-AUDIT.md`。

## 注意

- **`GPU0` は試験ビルド用を含む。** 上流によると `GPUTEST=1` はリリースに入っていない。`GPUDISPLAY=1` では `GPU0` が起動時のフレームバッファと Display A も持つ。上流の実機記録には、デスクトップが動いた回と本体全体が固まった回の両方がある。
- `UAR2` は上流のまま `NVDA0100` で、`_STA` が 0(OS から隠す)。他の型番の `SWOA0A01` とは扱いが違う。
- W4T 側では `iasl` でのコンパイルだけを確認した。UEFI のビルドと実機は未確認。

`ruje/` は以前 `acpi/HEG-001/` にあった ruje0504-2/winx 版(別の土台)。混ぜて使わないこと。
