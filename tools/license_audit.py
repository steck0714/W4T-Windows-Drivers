#!/usr/bin/env python3
"""List who holds copyright on the NintendoSwitchPkg files that were actually compiled into a build.
usage: license_audit.py [WORK_DIR] > clean/LICENSE-AUDIT-ja.md      (run after ./build.sh)
Header text only (first 4000 characters). It is a triage aid, not legal advice; a file with no notice
is NOT proven free of anybody's code."""
import re, sys
from pathlib import Path

work = Path(sys.argv[1] if len(sys.argv) > 1 else "work").resolve()
pkg = work / "NintendoSwitchPkg"
build = work / "Build/NintendoSwitch-AARCH64/RELEASE_GCC/AARCH64"
files = set()
for d in build.rglob("*"):
    if d.name in ("deps.txt", "dependency") or d.suffix == ".deps":
        for tok in re.split(r"[\s\\:]+", d.read_text(errors="ignore")):
            p = Path(tok)
            if "/NintendoSwitchPkg/" in tok and "Build" not in p.parts and p.is_file():
                files.add(p.resolve())
if not files:
    sys.exit("no dependency files found: run ./build.sh first")

groups = {k: [] for k in ("NVIDIA の著作権表示あり", "NVIDIA 表示なし / GPL（hekate 移植・U-Boot など）",
                          "許諾が緩いもの（BSD 等）", "ファイル内に表示なし（リポジトリ全体の GPL-2.0 扱い）")}
for p in sorted(files):
    head = p.read_text(errors="ignore")[:4000]
    if re.search(r"(?i)(copyright|\(c\))[^\n]*nvidia", head):
        k = 0
    elif re.search(r"GNU General Public|SPDX-License-Identifier:\s*GPL|GPL-2|ported from hekate|CTCaer", head):
        k = 1
    elif re.search(r"BSD|Redistribution and use", head):
        k = 2
    else:
        k = 3
    groups[list(groups)[k]].append(p.relative_to(pkg.resolve()).as_posix())

print("# bl33.bin にコンパイルされる NintendoSwitchPkg 内ファイルの著作権表示\n")
print(f"`tools/license_audit.py` の出力（ビルドした {len(files)} ファイル。EDK2 本体は含まない）。")
print("見出し部分の文字列による仕分けで、法的判断ではない。\n")
for name, items in groups.items():
    print(f"## {name}: {len(items)}\n")
    for i in items:
        print(f"- `{i}`")
    print()
