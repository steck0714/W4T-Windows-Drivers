#!/usr/bin/env python3
"""Copy the StorageXfer UEFI app (tools/storage-xfer/StorageXferApp) into NintendoSwitchPkg/Application and list it in
the DSC. usage: storage_xfer.py <NintendoSwitchPkg>
It is built as a stand-alone Build/.../AARCH64/StorageXferApp.efi (copied to out/StorageXfer.efi), not put in the
firmware volume, so it costs no flash space: run it from the UEFI Shell, or put it on the ESP / SD card."""
import shutil, sys
from pathlib import Path

pkg = Path(sys.argv[1])
app = "StorageXferApp"
dst = pkg / "Application" / app
if not dst.exists():
    shutil.copytree(Path(__file__).parent / "storage-xfer" / app, dst)
dsc = pkg / "NintendoSwitch.dsc"
t = dsc.read_text()
line = f"  NintendoSwitchPkg/Application/{app}/{app}.inf\n"
if line not in t:
    anchor = "  NintendoSwitchPkg/Drivers/SidebandButtonDxe/SidebandButtonDxe.inf"
    if t.count(anchor) != 1:
        sys.exit(f"storage_xfer: DSC anchor found {t.count(anchor)} times")
    dsc.write_text(t.replace(anchor, anchor + "\n" + line.rstrip("\n"), 1))
print("StorageXfer app added")
