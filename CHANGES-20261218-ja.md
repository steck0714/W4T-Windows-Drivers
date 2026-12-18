# 更新 2026-12-18（`winx-test` ブランチ）: bl33 のビルド失敗の修正

## 原因
steck0714/winx の `53fd107`（「Apply W4T-Windows-Drivers winx-test patches 0001-0028」）で、`patches/0001-0028` が上流にそのまま取り込まれた。
`build.sh` は上流の最新を取得したうえで `patches/*.patch` をもう一度当てるため、0001 の最初の hunk から
`patch does not apply` になり、`== patches ==` の段階でビルドが止まっていた（`MouseCursorDxe.c` / `SwitchBootEntries.c` など）。

## 修正（`build.sh` のみ）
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

## 未解決（今回の変更とは無関係）
- `--ruje-uefi` 系: ベースを `2a081e2` にしても、パッチ 0020 が ruje 側の `Library/PlatformBootManagerLib/LiteHomeBoot.c`（269行付近）に当たらず止まる。
  12-08 に確認した `--joycon` の通過は、0019 以降のパッチを追加する前の状態だったと思われる。CI の既定（push）では使わない経路。
