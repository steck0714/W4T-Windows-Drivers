#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Restore hayato41200/Windows-for-Switch's board hand-off on Erista (T210).

steck0714/winx carries HDH-001 (Lite) reductions that also reach the Erista image:
  - ClockManagementDxe only selects the clock source for SDMMC1 and I2C5,
  - PmicDxe no longer sets up I2C1 and the MAX77620 LDO1/LDO2/LDO4/MBLPD,
  - the FDF leaves PinMuxDxe out of the SWITCH_WOA profile.
This puts hayato41200's Erista values back. Lite / Mariko / OLED builds are unchanged.
usage: hayato_handoff.py <NintendoSwitchPkg>   (NOT TESTED ON HARDWARE)
"""
import re
import sys
from pathlib import Path

MARK = "WINX_HAYATO_HANDOFF"
NOT_ERISTA = ("defined(SWITCH_BOARD_LITE) || defined(SWITCH_LITE_TOUCH) || "
              "defined(SWITCH_BOARD_MARIKO) || defined(SWITCH_BOARD_OLED)")

CLOCKS = ["SBC1", "SBC2", "SBC3", "SBC4", "SBC5", "SBC6", "HOST1X", "DISP1",
          "SDMMC1", "SDMMC2", "SDMMC3", "SDMMC4", "I2C1", "I2C2", "I2C3", "I2C4", "I2C5", "I2C6"]

PMIC_INIT = f'''#if !({NOT_ERISTA})
    // {MARK}: hayato41200 Erista PMIC setup (I2C1 up, SD/LDO4/MBLPD/PCIe rails).
    Status = mClockProtocol->EnableI2c(I2C_1);
    if (EFI_ERROR(Status)) goto exit;
    i2c_init(I2C_1);
    max77620_send_byte(MAX77620_REG_LDO2_CFG, 0xF2);
    max77620_send_byte(MAX77620_REG_LDO4_CFG, (UINT8)(max77620_recv_byte(MAX77620_REG_LDO4_CFG) & ~0x02));
    max77620_send_byte(MAX77620_REG_CNFGGLBL1, (UINT8)(max77620_recv_byte(MAX77620_REG_CNFGGLBL1) | 0x40));
    max77620_send_byte(MAX77620_REG_LDO1_CFG, 0xCA);
#endif

'''


def once(pattern, repl, text, what):
    out, n = re.subn(pattern, repl, text, flags=re.S)
    if n != 1:
        sys.exit("hayato_handoff: %s found %d times" % (what, n))
    return out


def edit(path, fn):
    raw = path.read_bytes().decode("utf-8", "surrogateescape")
    if MARK in raw:
        return
    crlf = "\r\n" in raw
    text = fn(raw.replace("\r\n", "\n"))
    if crlf:
        text = text.replace("\n", "\r\n")
    path.write_bytes(text.encode("utf-8", "surrogateescape"))


def clock_table(text):
    def repl(m):
        rows = "".join("\t{ PERIPH_ID_%s, %s },\n" % (n, "CLOCK_ID_DISPLAY" if n == "DISP1" else "CLOCK_ID_PERIPH")
                       for n in CLOCKS)
        full = ("// %s: hayato41200 Erista table. PWM stays as hekate left it.\n" % MARK
                + "struct periph_clk_init periph_clk_init_table[] = {\n" + rows + "\t{ -1, },\n};\n")
        return "#if " + NOT_ERISTA + "\n" + m.group(0) + "#else\n" + full + "#endif\n"
    return once(r"struct periph_clk_init periph_clk_init_table\[\] = \{.*?\n\};\n", repl, text, "clock table")


def pmic(text):
    anchor = r"    // Install protocol\n    Status = gBS->InstallMultipleProtocolInterfaces\("
    return once(anchor, lambda m: PMIC_INIT + m.group(0), text, "PmicDxe install")


def fdf(text):
    pat = (r"!ifndef SWITCH_WOA\n(!ifndef SWITCH_LITE_TOUCH\n"
           r"  INF NintendoSwitchPkg/Drivers/PinMuxDxe/PinMuxDxe\.inf\n!endif\n)!endif\n")
    return once(pat, lambda m: "# %s: PinMuxDxe is also part of the SWITCH_WOA profile.\n" % MARK + m.group(1),
                text, "PinMuxDxe guard")


def main():
    pkg = Path(sys.argv[1])
    edit(pkg / "Drivers/ClockManagementDxe/Tegra210/clock.c", clock_table)
    edit(pkg / "Drivers/PmicDxe/Pmic.c", pmic)
    edit(pkg / "NintendoSwitch.fdf", fdf)
    print("hayato_handoff: ok")


if __name__ == "__main__":
    main()
