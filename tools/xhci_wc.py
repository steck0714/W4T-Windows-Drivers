#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""XhciDxeTegra: allocate non-coherent DMA buffers write-combined (hayato41200's edk2 XhciDxe patch).

With attribute 0 the buffers are mapped EFI_MEMORY_UC, i.e. Device memory on AArch64: an unaligned access
raises an alignment fault and every access is slow. usage: xhci_wc.py <NintendoSwitchPkg>
"""
import re
import sys
from pathlib import Path

path = Path(sys.argv[1]) / "Drivers/XhciDxeTegra/UsbHcMem.c"
raw = path.read_bytes().decode("utf-8", "surrogateescape")
pattern = r"(PciIo->AllocateBuffer \([^;]*?,\s*\r?\n[ \t]*)0(\r?\n[ \t]*\);)"
text, n = re.subn(pattern, r"\g<1>EFI_PCI_IO_ATTRIBUTE_MEMORY_WRITE_COMBINE\2", raw)
if n != 3:
    sys.exit("xhci_wc: patched %d calls, expected 3" % n)
path.write_bytes(text.encode("utf-8", "surrogateescape"))
print("xhci_wc: ok")
