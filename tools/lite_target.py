#!/usr/bin/env python3
"""Card header for the Switch Lite (HDH-001) bl33 build.
  lite_target.py check   <header.h>                    reject a header that is not a generated card header
  lite_target.py unbound <ruje checkout> <out.h>   placeholder header for COMPILE CHECKS ONLY (matches no card)
The real header is generated from the SD card with WindowsDrivers/t214/Hoag/drivers/Tegra210Sdhc/winarm/configure-target.py
and is never committed (it contains the card's disk GUID and serial)."""
import re, sys
from pathlib import Path

NEED = ("WINARM_FIRST", "WINARM_COUNT", "WINARM_SERIAL", "LITE_CARD_BYTES", "WINARM_MBR_SIGNATURE",
        "LiteIsHeader", "LiteIsPartition", "LiteIsBootSector", "LiteSelectWindowsPartition")

def check(path):
    t = Path(path).read_text(errors="replace")
    if re.search(r"@[A-Z0-9_]+@", t):
        sys.exit(f"lite_target: {path} still has @PLACEHOLDER@ fields (this is the .in template, not a generated header)")
    miss = [n for n in NEED if n not in t]
    if miss:
        sys.exit(f"lite_target: {path} is not a winarm-target.h (missing: {', '.join(miss)})")
    if "UNBOUND-COMPILE-CHECK" in t:
        print("lite_target: header is an UNBOUND placeholder: firmware matches NO card")
    print("lite_target: header ok")

def unbound(pkg, out):
    src = Path(pkg) / "WindowsDrivers/t214/Hoag/drivers/Tegra210Sdhc/winarm/winarm-target.h.in"
    t = src.read_text()
    z = lambda n: ",".join(["0x00"] * n)
    rep = {"WINARM_FIRST": "0", "WINARM_COUNT": "1", "FAT32_EXTENT": "", "WINARM_SERIAL": "0",
           "LITE_CARD_BYTES": "1048576", "WINARM_MBR_SIGNATURE": "0", "DISK_GUID": z(16),
           "TYPE_AND_GUID": z(32), "MBR_TAIL": z(70)}
    for k, v in rep.items():
        t = t.replace("@%s@" % k, v)
    left = re.findall(r"@[A-Z0-9_]+@", t)
    if left:
        sys.exit("lite_target: the template has fields this script does not know: %s" % sorted(set(left)))
    t = "/* UNBOUND-COMPILE-CHECK: placeholder values, matches no SD card. Do not flash. */\n" + t
    Path(out).parent.mkdir(parents=True, exist_ok=True)
    Path(out).write_text(t)
    print("lite_target: wrote UNBOUND placeholder header (compile check only)")

if __name__ == "__main__":
    a = sys.argv[1:]
    if len(a) == 2 and a[0] == "check": check(a[1])
    elif len(a) == 3 and a[0] == "unbound": unbound(a[1], a[2])
    else: sys.exit(__doc__)
