# 更新 2026-12-18（`winx-test` ブランチ）: bl33 のビルド失敗の修正

## 原因
steck0714/winx の `53fd107`（「Apply W4T-Windows-Drivers winx-test patches 0001-0028」）で、`patches/0001-0028` が上流にそのまま取り込まれた。
`build.sh` は上流の最新を取得したうえで `patches/*.patch` をもう一度当てるため、0001 の最初の hunk から
`patch does not apply` になり、`== patches ==` の段階でビルドが止まっていた（`MouseCursorDxe.c` / `SwitchBootEntries.c` など）。

## 修正（`build.sh` と `patches/ruje/`）
- 取得した `NintendoSwitchPkg` に 0001-0028 が**すべて**入っているか、作業用コピーに新しい順で逆適用して確かめる。
  全部入っていれば「already in upstream」と表示し、再適用しない。1つでも入っていなければ従来どおり順に適用する（衝突は失敗）。
- `--winx-rev=<40桁sha>` を追加。パッチ取り込み前の基点 `2a081e25012cacfa6194238d30c089770a7bebda` を指定すれば、28本を当てる従来のビルドを再現できる。
- `--skip-patch` は、上流に取り込み済みの tree では効かないので、その旨を表示して止まる（`--winx-rev` を使う）。
- `--ruje-uefi`（`--erista-dock` / `--joycon` を含む）は、ruje 側と取り込み済みの steck が `NintendoSwitch.fdf` で衝突するため、
  steck 側の既定を `2a081e2` に固定した（`--winx-rev` で変更可）。

## 確認したこと（ubuntu 24.04、`./build.sh`）
- オプションなし: 「already in upstream」→ `out/bl33.bin` 1048576 B、`--verify` OK（sha256 `bb32a835…`）。
- `--woa --erista-gpu`: 同じく通過、`--verify` OK（`96992d27…`）。
- `--winx-rev=2a081e25…`: 28本すべて適用され通過、`--verify` OK（`ae210c97…`）。
- 静的検査のみ。QEMU・実機は未確認。

## ruje 側（`--ruje-uefi` / `--erista-dock` / `--erista-wifi` / `--joycon`）も修正
- ベースを `2a081e2` に戻しても、パッチ 0020 が ruje 側の `Library/PlatformBootManagerLib/LiteHomeBoot.c` に当たらなかった
  （`BootWindows` の手前の行が ruje 側で違い、2 つ目の hunk の文脈がずれる）。変更内容は同じで、文脈だけを ruje 側に合わせた版を
  `patches/ruje/0020-winx-switchroot-lite-boot-bcd.patch` に置いた。
- `build.sh` は ruje 系のビルドのとき、`patches/ruje/` に同名のファイルがあればそちらを使う（表示は `applied … (ruje variant)`）。
  `patches/*.patch` 本体は変えていない（`--winx-rev` の旧基点ビルドと、取り込み済みの判定はこれまでどおり）。
- 確認（静的検査のみ、`--verify` OK）: `--ruje-uefi` `12f0264a…` / `--erista-dock` `60e577b5…` / `--joycon` `2f5616ce…` / `--erista-dock --erista-wifi` `d6b4b00a…`。
  0020 以外のパッチは ruje 側でそのまま当たった。QEMU・実機は未確認。
## Erista と Lite の両方をビルドできるようにした
- `./build.sh --lite` を追加（ruje0504-2/winx の Lite プロファイル。`docs/hdh001-home/README.md` の `-D SWITCH_LITE_*` 一式、EHCI/xHCI/BIGFD/FSDRV なし）。
  `--ruje-uefi` を含む。`--erista-*` / `--joycon` / `--woa` / `--fast-init` とは併用できない（Erista と Lite は別々に作る）。
- Lite のファームは **SDカードごとの `winarm-target.h`**（ディスクGUID・シリアル・区画位置。Git に入れない）が要る。
  - 実機用: `--lite-target=/path/winarm-target.h`（`WindowsDrivers/t214/Hoag/drivers/Tegra210Sdhc/winarm/configure-target.py` でそのカードから作る）。`@…@` が残ったテンプレートは拒否する（`tools/lite_target.py check`）。
  - 確認用: `--lite-unbound` はダミー値のヘッダで**コンパイルだけ**確認する。出力は `out/bl33-lite-UNBOUND.bin` と `out/DO-NOT-FLASH.txt`。どのSDにも合わない。
- NTFS-3G UEFI 1.9 の `ntfs_aa64_ro.efi` を取得して sha256 を確認（`LiteSdTest/` に置く）。
- `tools/check_refs.py` に `--skip MACRO` を追加。`--lite` / `--no-fsdrv` では使わない EfiFs の `.inf` を欠落扱いにしない。
- CI(`build.yml`): `erista`(既定)と `lite`(`--lite --lite-unbound`)の matrix にした。成果物は `bl33-erista` / `bl33-lite`。dispatch の入力は erista にだけ効く。
  `skip_patch0001` は、取り込み済みの上流では使えないので `--winx-rev=2a081e2…` を付けるようにした。
- 確認（静的検査のみ）: `--lite --lite-unbound` で `bl33-lite-UNBOUND.bin` 921600 B、verify OK。`--lite` だけ・`--lite --woa`・`--lite-unbound` だけは分かりやすいメッセージで止まる。
  Erista の既定(`d615d690…`)と `--no-fsdrv`(`25ebbdc6…`)も引き続き通る。
- 未対応: Lite の `bl31.bin`（LineageOS ATF + `patches/atf`）と hekate の ini は、この builder では作らない。実機・QEMU は未確認。

