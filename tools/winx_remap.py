#!/usr/bin/env python3
"""Add tools/winx-remap/WinxRemapDxe to NintendoSwitchPkg (DSC + firmware volume).  usage: winx_remap.py <NintendoSwitchPkg>
The driver does nothing unless an image under \\switchroot\\winx\\windows\\ is started."""
import shutil, sys
from pathlib import Path
pkg = Path(sys.argv[1]); dst = pkg / "Drivers/WinxRemapDxe"
if not dst.exists():
    shutil.copytree(Path(__file__).parent / "winx-remap/WinxRemapDxe", dst)
for name, prefix in (("NintendoSwitch.dsc", "  "), ("NintendoSwitch.fdf", "  INF ")):
    p = pkg / name; raw = p.read_bytes().decode()
    nl = "\r\n" if "\r\n" in raw else "\n"
    line = prefix + "NintendoSwitchPkg/Drivers/WinxRemapDxe/WinxRemapDxe.inf"
    anchor = prefix + "NintendoSwitchPkg/Drivers/SidebandButtonDxe/SidebandButtonDxe.inf"
    if line in raw: continue
    if raw.count(anchor) != 1: sys.exit(f"winx_remap: anchor found {raw.count(anchor)} times in {name}")
    p.write_bytes(raw.replace(anchor, anchor + nl + line, 1).encode())
print("winx remap driver added")
