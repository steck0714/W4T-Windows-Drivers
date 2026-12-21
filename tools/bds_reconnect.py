#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""BDS: connect UEFI drivers again after board bring-up, before the boot menu.

PlatformBootManagerAfterConsole connects all drivers and then waits for UsbPowerAuditDxe (USB-C, XUSB, touch power).
Controllers that only come up during that wait were not connected again before the menu opened.
Usage: bds_reconnect.py <NintendoSwitchPkg>
"""
import re, sys
from pathlib import Path

MARK = "WINX_BDS_RECONNECT"


def apply(text):
    if MARK in text:
        return text
    eol = "\r\n" if "\r\n" in text else "\n"
    # the closing braces of the bounded wait: for -> if (Started found) -> block
    pat = re.compile(r"(gBS->Stall \(100000\);\r?\n      \}\r?\n)(    \}\r?\n  \}\r?\n)")
    add = eol.join([
        "",
        "      // " + MARK + ": power is up now, so bind the drivers that could not start before it.",
        "      EfiBootManagerConnectAll ();",
        ""])
    out, n = pat.subn(lambda m: m.group(1) + add + m.group(2), text)
    if n != 1:
        raise ValueError("board-init wait not found exactly once (%d)" % n)
    return out


def remove(text):
    """Undo apply(): used by build.sh so upstream trees that already carry these lines still pass the patch check."""
    return re.sub(r"\r?\n      // " + MARK + r"[^\n]*\n      EfiBootManagerConnectAll \(\);\r?\n", "", text)


if __name__ == "__main__":
    p = Path(sys.argv[1]) / "Library/PlatformBootManagerLib/PlatformBm.c"
    old = p.read_bytes().decode("utf-8", "surrogateescape")
    fn = remove if "--remove" in sys.argv[2:] else apply
    p.write_bytes(fn(old).encode("utf-8", "surrogateescape"))
    print("bds_reconnect: ok")
