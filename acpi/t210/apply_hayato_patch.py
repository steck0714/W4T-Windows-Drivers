#!/usr/bin/env python3
"""Add the hayato41200 DISP (ACPI\\SWOA0E01) and GPU0 (ACPI\\SWOA0F01) nodes to a WinX DSDT. Idempotent.

  python3 apply_hayato_patch.py path/to/Dsdt.winx-usually.asl

Works on a pristine DSDT and on one already patched by apply_gpu_patch.py. If both are wanted, run
apply_gpu_patch.py FIRST (its 'already patched' test looks for SWITCH_ERISTA_GPU, which this patch also mentions).
Changes (nothing is active unless the matching -D flag is given, so existing builds are unchanged):
  1. hayato-swoa.asl.inc inserted before the Lite display node:
       -D SWITCH_HAYATO_DISPLAY=1  DISP = SWOA0E01   -D SWITCH_HAYATO_GPU=1  GPU0 = SWOA0F01
  2. PWRB MAX77620 0x3C connection Exclusive -> Shared when SWITCH_HAYATO_GPU is set (GPU0 shares it for
     GPIO6 = VDD_GPU enable; Exclusive makes the GPU0 open fail with STATUS_DEVICE_BUSY, hayato R411).
SWITCH_HAYATO_GPU and SWITCH_ERISTA_GPU (SWOA0F02) both define GPU0: the include turns itself off when
SWITCH_ERISTA_GPU is also set, so build one or the other.
"""
import pathlib, sys

path = pathlib.Path(sys.argv[1])
text = path.read_text(encoding="utf-8")
if "SWITCH_HAYATO_GPU" in text:
    print("already patched"); sys.exit(0)
inc = (pathlib.Path(__file__).resolve().parent / "hayato-swoa.asl.inc").read_text(encoding="utf-8")

pwrb_old = '                I2cSerialBusV2 (0x003C, ControllerInitiated, 400000, AddressingMode7Bit, "\\\\_SB.I2C5", 0x00, ResourceConsumer, , Exclusive, )\n'
pwrb_shared = pwrb_old.replace("Exclusive", "Shared")
cond = "#if defined(SWITCH_ERISTA_GPU) || defined(SWITCH_HAYATO_GPU)\n"
guarded = "#ifdef SWITCH_ERISTA_GPU\n" + pwrb_shared + "#else\n" + pwrb_old + "#endif\n"
if text.count(guarded) == 1:                                    # after apply_gpu_patch.py
    text = text.replace("#ifdef SWITCH_ERISTA_GPU\n" + pwrb_shared, cond + pwrb_shared)
elif text.count(pwrb_old) == 1:                                 # pristine DSDT
    text = text.replace(pwrb_old, cond + pwrb_shared + "#else\n" + pwrb_old + "#endif\n")
else:
    sys.exit("cannot patch: PWRB 0x3C connection not found in a known form")
anchor = "#ifdef SWITCH_LITE_DISPLAY\n        // Display-only ownership"
if text.count(anchor) != 1:
    sys.exit(f"cannot patch: insert point found {text.count(anchor)} times (expected 1)")
text = text.replace(anchor, inc + anchor)
path.write_text(text, encoding="utf-8")
print("patched", path)
