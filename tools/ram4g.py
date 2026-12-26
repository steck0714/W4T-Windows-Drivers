#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""--ram-4g: do not give the RAM above 4 GiB (bank 1, 0x100000000-0x170000000) to UEFI / the OS.

A test build for BUGCODE_USB_DRIVER (0xFE) seen with both EHCI and xHCI: it shows whether DMA above
4 GiB is involved. Costs 1.75 GiB of RAM. NOT TESTED ON HARDWARE.
usage: ram4g.py <NintendoSwitchPkg>
"""
import re
import sys
from pathlib import Path

path = Path(sys.argv[1]) / "Include/Device/MemoryMap.h"
text = path.read_bytes().decode("utf-8", "surrogateescape")
# only the hekate map (the one we build) has this comment
pattern = r"[ \t]*\{\r?\n[ \t]*// HLOS memory 4 \(bank 1\)\r?\n[ \t]*0x100000000,[^}]*\},?[ \t]*\r?\n"
text, n = re.subn(pattern, "", text)
if n != 1:
    sys.exit("ram4g: bank 1 descriptor found %d times" % n)
path.write_bytes(text.encode("utf-8", "surrogateescape"))
print("ram4g: RAM above 4 GiB removed from the memory map")
