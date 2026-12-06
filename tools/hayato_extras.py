#!/usr/bin/env python3
"""Add hayato41200/Windows-for-Switch SwitchTouchDxe and SwitchMenuApp to a NintendoSwitchPkg checkout.

usage: hayato_extras.py <ref_hayato> <NintendoSwitchPkg> [menu] [touch]   (default: menu)

Existing files are never replaced: a module the package already has is left alone and no DSC/FDF line is added for it.
The new modules are listed under `!ifdef SWITCH_HAYATO_EXTRAS` so a build without the flag is unchanged.
Fails (exit 1) if an anchor line is missing or an INF does not exist after the copy.
"""
import shutil, sys
from pathlib import Path

ref, pkg = Path(sys.argv[1]), Path(sys.argv[2])
want = set(sys.argv[3:]) or {"menu"}
ALL = {"touch": ("Drivers/SwitchTouchDxe", "SwitchTouchDxe.inf"), "menu": ("Application/SwitchMenuApp", "SwitchMenuApp.inf")}
MODS = [ALL[k] for k in ("touch", "menu") if k in want]
dsc_lines, fdf_lines = [], []
for d, inf in MODS:
    dst = pkg / d
    if dst.exists():
        print(f"skip {d}: already in the package")
        continue
    if not (ref / d / inf).exists():
        sys.exit(f"hayato_extras: {d}/{inf} not found in {ref}")
    shutil.copytree(ref / d, dst)
    dsc_lines.append(f"  NintendoSwitchPkg/{d}/{inf}")
    fdf_lines.append(f"  INF NintendoSwitchPkg/{d}/{inf}")
    print(f"added {d}")

def insert(path, anchor, lines):
    if not lines:
        return
    text = path.read_text()
    if text.count(anchor) != 1:
        sys.exit(f"hayato_extras: anchor not unique in {path.name}: {anchor!r} x{text.count(anchor)}")
    text = text.replace(anchor, anchor + "\n!ifdef SWITCH_HAYATO_EXTRAS\n" + "\n".join(lines) + "\n!endif", 1)
    path.write_text(text)

insert(pkg / "NintendoSwitch.dsc", "  NintendoSwitchPkg/Drivers/SidebandButtonDxe/SidebandButtonDxe.inf", dsc_lines)
insert(pkg / "NintendoSwitch.fdf", "  INF NintendoSwitchPkg/Drivers/SidebandButtonDxe/SidebandButtonDxe.inf", fdf_lines)

if "touch" in want:
    # SwitchTouchDxe REPLACES TouchPanelDxe in the FV (source stays in the package): both drive the same FTM4 on I2C3
    # and read the same event FIFO, so running both steals events and lets two drivers reprogram one controller.
    fdf = pkg / "NintendoSwitch.fdf"
    t = fdf.read_text()
    line = "  INF NintendoSwitchPkg/Drivers/TouchPanelDxe/TouchPanelDxe.inf"
    if t.count(line) != 1:
        sys.exit(f"hayato_extras: TouchPanelDxe FDF line found {t.count(line)} times (expected 1)")
    fdf.write_text(t.replace(line, "!ifndef SWITCH_HAYATO_TOUCH\n" + line + "\n!endif", 1))
