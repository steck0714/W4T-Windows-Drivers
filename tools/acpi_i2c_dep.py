#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Erista: FAN0 (switchfan) and BAT0 (switchbattery) depend on I2C1, as the Lite profile already declares.

Both drivers open an I2C1 target while the device starts. Without _DEP Windows may start them before
tegra210i2c.sys, the open fails and the device shows "!" (switchfan also owns the backlight).
usage: acpi_i2c_dep.py <NintendoSwitchPkg>   (NOT TESTED ON HARDWARE)
"""
import sys
from pathlib import Path

MARK = "WINX_I2C_DEP"


def main():
    path = Path(sys.argv[1]) / "OperatingSystems/Windows/Acpi/SwitchExtensions.asl"
    raw = path.read_bytes().decode("utf-8", "surrogateescape")
    if MARK in raw:
        return
    crlf = "\r\n" in raw
    t = raw.replace("\r\n", "\n")
    dep = "            Name (_DEP, Package () { \\_SB.I2C1 })   // " + MARK + "\n"
    for dev, after in (("BAT0", "#ifdef SWITCH_LITE_SYSTEM\n            Name (_DEP, Package () { \\_SB.I2C1 })\n#endif\n"),
                       ("FAN0", None)):
        start = t.find("        Device (%s)\n        {\n" % dev)
        if start < 0 or t.count("        Device (%s)\n" % dev) != 1:
            sys.exit("acpi_i2c_dep: %s not found once" % dev)
        uid = t.index("            Name (_UID, Zero)\n", start)
        if after is None:
            t = t[:uid] + dep + t[uid:]
        else:
            at = t.find(after, start)
            if not start < at < uid:
                sys.exit("acpi_i2c_dep: %s _DEP block changed" % dev)
            t = t[:at] + "#ifdef SWITCH_LITE_SYSTEM\n            Name (_DEP, Package () { \\_SB.I2C1 })\n#else\n" + dep + "#endif\n" + t[at + len(after):]
    if crlf:
        t = t.replace("\n", "\r\n")
    path.write_bytes(t.encode("utf-8", "surrogateescape"))
    print("acpi_i2c_dep: ok")


if __name__ == "__main__":
    main()
