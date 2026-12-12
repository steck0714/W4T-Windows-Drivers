#!/usr/bin/env python3
"""Copy the read-only probe apps (tools/gpuprobe/*) into NintendoSwitchPkg/Application and list them under
`!ifdef SWITCH_GPU_PROBE` in the DSC.  usage: gpu_probe.py <NintendoSwitchPkg>
(stand-alone .efi files in Build/.../AARCH64/, not put in the firmware volume)"""
import shutil, sys
from pathlib import Path
pkg = Path(sys.argv[1]); apps = ("GpuProbeApp", "XusbProbeApp")
for app in apps:
    dst = pkg / "Application" / app
    if not dst.exists():
        shutil.copytree(Path(__file__).parent / "gpuprobe" / app, dst)
dsc = pkg / "NintendoSwitch.dsc"; t = dsc.read_text()
lines = "".join(f"  NintendoSwitchPkg/Application/{a}/{a}.inf\n" for a in apps)
if lines.splitlines()[0] not in t:
    anchor = "  NintendoSwitchPkg/Drivers/SidebandButtonDxe/SidebandButtonDxe.inf"
    if t.count(anchor) != 1: sys.exit(f"gpu_probe: DSC anchor found {t.count(anchor)} times")
    dsc.write_text(t.replace(anchor, anchor + "\n!ifdef SWITCH_GPU_PROBE\n" + lines + "!endif", 1))
print("probe apps added")
