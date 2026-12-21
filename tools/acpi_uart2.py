#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Give the UART-B ACPI node (\\_SB.UAR2) an ID that no inbox Windows driver matches.

With NVDA0100 the Windows ARM64 inbox driver binds the node and touches UART-B before anything clocks it
(SError reported on a Mariko console). switchjoy.inf (steck0714/W4T-Windows-Drivers) matches SWOA0A01 and
enables the clock and releases reset itself before the first register access.

usage: acpi_uart2.py path/to/NintendoSwitchPkg      (idempotent; fails if no UAR2 node is found)
"""
import pathlib
import re
import sys

NODE = re.compile(rb'(Device\s*\(\s*UAR2\s*\).*?Method\s*\(\s*_HID\b.*?Return\s*\(\s*")(NVDA0100|SWOA0A01)(")', re.S)


def main(root):
    found = 0
    for path in sorted(pathlib.Path(root).rglob("*")):
        if path.suffix.lower() not in (".asl", ".asi") or not path.is_file():
            continue
        data = path.read_bytes()
        new, n = NODE.subn(rb"\1SWOA0A01\3", data)
        if not n:
            continue
        found += n
        if new != data:
            path.write_bytes(new)
        print("UAR2 _HID = SWOA0A01: %s" % path)
    if not found:
        sys.exit("acpi_uart2: no Device (UAR2) with _HID NVDA0100 under %s" % root)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
