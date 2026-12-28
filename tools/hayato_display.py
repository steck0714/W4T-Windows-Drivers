#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Erista panel and GPU devices from hayato41200/Windows-for-Switch (R408/R410/R447).

Copies, at build time, from the hayato tree build.sh already fetched, the DSDT nodes
  DISP (ACPI\\SWOA0E01, switchdisplay.sys) and GPU0 (ACPI\\SWOA0F01, switchgpu.sys).
Both trees reserve the same GOP framebuffer (0xDFB80000), which switchdisplay expects.
GPU0 (SWOA0F01) and --erista-gpu's SWOA0F02 describe the same registers, so with --display-only (build.sh uses
it together with --erista-gpu, for the TegraGpu driver) only DISP is copied.
usage: hayato_display.py <NintendoSwitchPkg> <ref_hayato> [--display-only]   (NOT TESTED ON HARDWARE)
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from hayato_wifi import between, once, read, write  # noqa: E402

MARK = "WINX_HAYATO_DISPLAY"


def once_index(text, mark):
    if text.count(mark) != 1:
        sys.exit("hayato_display: %r not found once" % mark)
    return text.index(mark)


def main(pkg, ref, display_only=False):
    asl = pkg / "OperatingSystems/Windows/Acpi/SwitchExtensions.asl"
    text = read(asl)
    if MARK in text:
        print("hayato_display: already applied")
        return
    nodes = between(read(ref / "AcpiTables/Dsdt/Dsdt.asl"),
                    "        // R408: built-in panel", "        // R374: power button", "DISP and GPU0 nodes")
    for hid in ('"SWOA0E01"', '"SWOA0F01"'):
        if nodes.count(hid) != 1:
            sys.exit("hayato_display: %s not found once in the hayato nodes" % hid)
    if display_only:
        nodes = nodes[:once_index(nodes, "        // R410:")]
        if '"SWOA0E01"' not in nodes or '"SWOA0F01"' in nodes:
            sys.exit("hayato_display: could not split DISP from GPU0")
    fb = read(pkg / "Include/Device/MemoryMap.h")
    if "0xdfb80000" not in fb:
        sys.exit("hayato_display: GOP framebuffer 0xDFB80000 not reserved in this tree")
    anchor = "#if defined(SWITCH_ACPI_SWOA_ENABLE) || defined(SWITCH_LITE_FAN)\n"
    block = "        // %s\n#if !defined(SWITCH_BOARD_LITE) && !defined(SWITCH_BOARD_MARIKO)\n%s#endif\n" % (MARK, nodes)
    write(asl, once(text, anchor, block + anchor, "DSDT insert point"))
    print("hayato_display: ok")


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]), "--display-only" in sys.argv[3:])
