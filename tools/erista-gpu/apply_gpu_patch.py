#!/usr/bin/env python3
"""Add the Erista GPU node to a WinX DSDT. Idempotent. Copied from W4T acpi/t210 (test branch); this copy also accepts the
current winx layout (OperatingSystems/Windows/Acpi/SwitchExtensions.asl).

  python3 apply_gpu_patch.py path/to/Dsdt.winx-usually.asl

Changes, all under `#ifdef SWITCH_ERISTA_GPU` so other builds are unchanged:
  1. CPUC CAR window 0x60006000/0x1000 -> 0x60006000/0x100. switchcpu.sys only
     touches 0x020, 0x0E0 and 0x0E4, and the full-page claim overlaps the GPU
     clock/reset registers at 0x60006280 and PLLP_OUT5 at 0x6000667C.
  2. PWRB MAX77620 0x3C connection Exclusive -> Shared, so GPU0 can use the
     same I2C5 target for GPIO6 (EN of the GPU rail).
  3. GPU0 (SWOA0F02) inserted from gpu0.asl.inc.
Build the DSDT with -DSWITCH_ERISTA_GPU=1. GPU0 always lists the LIC window because
TegraGpu requires it (the interrupt path is untested on Erista).
"""
import pathlib, re, sys

path = pathlib.Path(sys.argv[1])
text = path.read_text(encoding="utf-8")
here = pathlib.Path(__file__).resolve().parent
gpu = (here / "gpu0.asl.inc").read_text(encoding="utf-8")

# winx layout that already has its own Icosa GPU node (ruje's SWOA0F01, powered
# through FAN0). TegraGpu binds SWOA0F02 and drives the GPU rail itself, so swap
# the node and drop FAN0's claim on the same I2C5 targets (0x1C is Exclusive).
if "t210/Icosa/Acpi/Windows.asl" in text:
    node = path.parents[3] / "Platforms/Switch/t210/Icosa/Acpi/Windows.asl"
    if '"SWOA0F02"' in node.read_text(encoding="utf-8"):
        print("already patched"); sys.exit(0)
    fan = re.compile(r"#if defined\(SWITCH_ERISTA_GPU\) && defined\(SWITCH_BOARD_ICOSA\)\n"
                     r"[ \t]*// MAX77621 GPU[^\n]*\n(?:[ \t]*I2cSerialBusV2 [^\n]*\n){2}#endif\n")
    if len(fan.findall(text)) != 1:
        sys.exit("cannot patch: FAN0 GPU rail block not found exactly once")
    for needed in ("Memory32Fixed (ReadWrite, 0x60006000, 0x00000100)",
                   'I2cSerialBusV2 (0x003C, ControllerInitiated, 400000, AddressingMode7Bit, "\\\\_SB.I2C5", 0x00, ResourceConsumer, , Shared, )'):
        if needed not in text:
            sys.exit("cannot patch: expected resource split missing: " + needed)
    node.write_text(gpu, encoding="utf-8")
    path.write_text(fan.sub("", text), encoding="utf-8")
    print("patched (SWOA0F02 replaces SWOA0F01)", path)
    sys.exit(0)

if "SWITCH_ERISTA_GPU" in text:
    print("already patched"); sys.exit(0)

cpuc_old = "                Memory32Fixed (ReadWrite, 0x60006000, 0x00001000)\n"
cpuc_new = ("#ifdef SWITCH_ERISTA_GPU\n"
            "                Memory32Fixed (ReadWrite, 0x60006000, 0x00000100)\n"
            "#else\n" + cpuc_old + "#endif\n")
pwrb_old = '                I2cSerialBusV2 (0x003C, ControllerInitiated, 400000, AddressingMode7Bit, "\\\\_SB.I2C5", 0x00, ResourceConsumer, , Exclusive, )\n'
pwrb_new = ("#ifdef SWITCH_ERISTA_GPU\n" + pwrb_old.replace("Exclusive", "Shared") +
            "#else\n" + pwrb_old + "#endif\n")
anchor = "#ifdef SWITCH_LITE_DISPLAY\n        // Display-only ownership"
if text.count(anchor) == 0:   # winx 2a081e2+: GPU0 goes in front of the fan block, still inside the SWOA scope
    anchor = "#if defined(SWITCH_ACPI_SWOA_ENABLE) || defined(SWITCH_LITE_FAN)\n"
for name, old in (("CPUC window", cpuc_old), ("PWRB connection", pwrb_old), ("insert point", anchor)):
    if text.count(old) != 1:
        sys.exit(f"cannot patch: {name} found {text.count(old)} times (expected 1)")
text = text.replace(cpuc_old, cpuc_new).replace(pwrb_old, pwrb_new)
text = text.replace(anchor, gpu + anchor)
path.write_text(text, encoding="utf-8")
print("patched", path)
