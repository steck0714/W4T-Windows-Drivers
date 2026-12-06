#!/usr/bin/env python3
"""Copy tools/gpuprobe/GpuProbeApp into NintendoSwitchPkg/Application and list it under `!ifdef SWITCH_GPU_PROBE` in the DSC.
usage: gpu_probe.py <NintendoSwitchPkg>   (the app is a stand-alone .efi in Build/.../AARCH64/, not put in the firmware volume)"""
import shutil, sys
from pathlib import Path
pkg = Path(sys.argv[1]); src = Path(__file__).parent / "gpuprobe/GpuProbeApp"
dst = pkg / "Application/GpuProbeApp"
if not dst.exists():
    shutil.copytree(src, dst)
dsc = pkg / "NintendoSwitch.dsc"; t = dsc.read_text()
inf = "  NintendoSwitchPkg/Application/GpuProbeApp/GpuProbeApp.inf"
if inf not in t:
    a = "  NintendoSwitchPkg/Drivers/SidebandButtonDxe/SidebandButtonDxe.inf"
    if t.count(a) != 1: sys.exit(f"gpu_probe: DSC anchor found {t.count(a)} times")
    dsc.write_text(t.replace(a, a + "\n!ifdef SWITCH_GPU_PROBE\n" + inf + "\n!endif", 1))
print("gpu probe added")
