#!/usr/bin/env python3
"""Stage the upstream EDK2 xHCI driver under the Tegra-specific module name."""

from __future__ import annotations

import pathlib
import re
import shutil
import sys
import uuid


FILES = (
    "Xhci.c",
    "XhciReg.c",
    "XhciSched.c",
    "UsbHcMem.c",
    "UsbHcMem.h",
    "ComponentName.c",
    "ComponentName.h",
    "Xhci.h",
    "XhciReg.h",
    "XhciSched.h",
    "XhciDxe.uni",
    "XhciDxeExtra.uni",
    "XhciDxe.inf",
)


def main() -> int:
    if len(sys.argv) != 3:
        raise SystemExit("usage: prepare_xhci_tegra.py <edk2> <NintendoSwitchPkg>")

    edk2 = pathlib.Path(sys.argv[1]).resolve()
    package = pathlib.Path(sys.argv[2]).resolve()
    source = edk2 / "MdeModulePkg" / "Bus" / "Pci" / "XhciDxe"
    target = package / "Drivers" / "XhciDxeTegra"
    missing = [name for name in FILES if not (source / name).is_file()]
    if missing:
        raise SystemExit(f"EDK2 XhciDxe source is incomplete: {', '.join(missing)}")

    target.mkdir(parents=True, exist_ok=True)
    for name in FILES:
        out_name = name
        if name == "XhciDxe.uni":
            out_name = "XhciDxeTegra.uni"
        elif name == "XhciDxe.inf":
            out_name = "XhciDxeTegra.inf"
        shutil.copyfile(source / name, target / out_name)

    inf_path = target / "XhciDxeTegra.inf"
    inf = inf_path.read_text(encoding="utf-8")
    guid = uuid.uuid5(uuid.NAMESPACE_URL, "https://github.com/tianocore/edk2/MdeModulePkg/Bus/Pci/XhciDxe/XhciDxe.inf").__str__()
    inf, base_count = re.subn(r"(?m)^\s*BASE_NAME\s*=\s*XhciDxe\s*$", "  BASE_NAME                      = XhciDxeTegra", inf)
    inf, uni_count = re.subn(r"(?m)^\s*MODULE_UNI_FILE\s*=\s*XhciDxe\.uni\s*$", "  MODULE_UNI_FILE                = XhciDxeTegra.uni", inf)
    inf, guid_count = re.subn(r"(?im)^\s*FILE_GUID\s*=\s*[0-9a-f-]+\s*$", f"  FILE_GUID                      = {guid}", inf)
    if (base_count, uni_count, guid_count) != (1, 1, 1):
        raise SystemExit("unexpected upstream XhciDxe.inf format; refusing to stage a partial driver")
    inf_path.write_text(inf, encoding="utf-8")

    # Keep the upstream ComponentName string "Usb Xhci Driver": UsbPowerAuditDxe
    # uses that stable UEFI driver name to locate the driver binding.
    print(f"Staged TianoCore XhciDxe as {target / 'XhciDxeTegra.inf'} (not NVIDIA source)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
