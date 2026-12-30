#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Erista on-board Wi-Fi hand-off from hayato41200/Windows-for-Switch (R404/R405).

Copies, at build time, from the hayato tree build.sh already fetched:
  - R404WifiPcie (rails, PCIe port 1, BCM4356 BARs) into UsbPowerAuditDxe, run
    after the board bring-up;
  - the DSDT node WLN0 (ACPI\\SWOA0D01, what switchwlan.sys binds).
The node is always reported present, as upstream does.
usage: hayato_wifi.py <NintendoSwitchPkg> <ref_hayato>   (NOT TESTED ON HARDWARE here)
"""
import sys
from pathlib import Path

MARK = "WINX_HAYATO_WIFI"


def read(path):
    return path.read_bytes().decode("utf-8", "surrogateescape").replace("\r\n", "\n")


def write(path, text):
    path.write_bytes(text.encode("utf-8", "surrogateescape"))


def between(text, start, end, what):
    if text.count(start) != 1 or text.count(end) != 1 or text.index(end) < text.index(start):
        sys.exit("hayato_wifi: %s not found in the hayato tree" % what)
    return text[text.index(start):text.index(end)]


def once(text, old, new, what):
    if text.count(old) != 1:
        sys.exit("hayato_wifi: %s found %d times" % (what, text.count(old)))
    return text.replace(old, new)


def main(pkg, ref):
    src_c = pkg / "Drivers/UsbPowerAuditDxe/UsbPowerAudit.c"
    inf = pkg / "Drivers/UsbPowerAuditDxe/UsbPowerAudit.inf"
    asl = pkg / "OperatingSystems/Windows/Acpi/SwitchExtensions.asl"
    text = read(src_c)
    if MARK in text:
        print("hayato_wifi: already applied")
        return
    block = between(read(ref / "Drivers/UsbPowerAuditDxe/UsbPowerAudit.c"),
                    "// R404: Wi-Fi, stage 1.", "// RunTest, then the Wi-Fi PCIe probe", "R404 block")
    node = between(read(ref / "AcpiTables/Dsdt/Dsdt.asl"),
                   "        // R405: Wi-Fi for switchwifi.sys", "        // R408: built-in panel", "WLN0 node")
    # upstream keeps the log on screen for 3 s. Since R451H (2026-12-29) the line reads `R451_TRIM ? 100000 : 3000000`,
    # and R451_TRIM is defined outside this block, so both spellings become a plain 100 ms stall.
    stall = "gBS->Stall (R451_TRIM ? 100000 : 3000000);"
    if stall not in block:
        stall = "gBS->Stall (3000000);"
    block = once(block, stall, "gBS->Stall (100000);", "final stall")
    # R452H+ declare these outside this block (their settings screen reads them); declare them here.
    decls = [d for name, d in (("mR404Found", "STATIC BOOLEAN mR404Found;\n"),
                               ("mR404Why", "STATIC CONST CHAR16 *mR404Why;\n"))
             if name in block and d.rstrip(";\n") not in block]
    if decls:
        block = "".join(decls) + "\n" + block
    wrapper = ("// %s: board bring-up first (XUSB takes PLLE), then PCIe.\n"
               "STATIC VOID EFIAPI R404RunAll (EFI_EVENT Event, VOID *Context) {\n"
               "  RunTest (Event, Context);\n"
               "  R404WifiPcie ();\n"
               "}\n\n" % MARK)
    text = once(text, "EFI_STATUS EFIAPI UsbPowerAuditEntryPoint (",
                block + wrapper + "EFI_STATUS EFIAPI UsbPowerAuditEntryPoint (", "entry point")
    text = once(text, "RunTest, SystemTable, &mStartEvent", "R404RunAll, SystemTable, &mStartEvent", "timer callback")
    text = once(text, "#include <Protocol/BlockIo.h>\n",
                "#include <Protocol/BlockIo.h>\n#include <Protocol/Cpu.h>\n", "includes")
    inf_text = once(read(inf), "  gEfiBlockIoProtocolGuid\n",
                    "  gEfiBlockIoProtocolGuid\n  gEfiCpuArchProtocolGuid\n", "inf protocols")
    anchor = "#if defined(SWITCH_ACPI_SWOA_ENABLE) || defined(SWITCH_LITE_FAN)\n"
    asl_text = once(read(asl), anchor, node + anchor, "DSDT insert point")
    write(src_c, text)
    write(inf, inf_text)
    write(asl, asl_text)
    print("hayato_wifi: ok")


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]))
