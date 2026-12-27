#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""EhciDxeTegra: at ExitBootServices also disable the USB1 wrapper interrupts that the OS cannot acknowledge.

The wrapper shares the EHCI interrupt line; Windows' inbox usbehci only knows the EHCI registers.
Cleared: wake enables in USB_SUSP_CTRL (bits 2-4, Linux phy-tegra-usb.c) and PHY clock valid interrupt
(bit 9), and the sensor interrupt enables in PHY_VBUS_SENSORS (bits 0, 8, 16, 24). Bit 9 and the sensor
bits are inferred from the register layout, not from a datasheet.
usage: ehci_irq.py <NintendoSwitchPkg>   (NOT TESTED ON HARDWARE)
"""
import sys
from pathlib import Path

MARK = "WINX_EHCI_IRQ"
OLD = "    UsbWr (USB1_PHY_VBUS_WAKEUP_ID, Val);\n"
NEW = OLD + """
    // WINX_EHCI_IRQ: nothing but the EHCI core may raise the shared interrupt once the OS owns it.
    UsbAnd (USB1_SUSP_CTRL, ~(UINT32)(BIT2 | BIT3 | BIT4 | BIT9));
    UsbAnd (USB1_PHY_VBUS_SENSORS, ~(UINT32)(BIT0 | BIT8 | BIT16 | BIT24));
"""


def main():
    path = Path(sys.argv[1]) / "Drivers/EhciPciEmulationDxe/PciEmulation.c"
    raw = path.read_bytes().decode("utf-8", "surrogateescape")
    if MARK in raw:
        return
    crlf = "\r\n" in raw
    t = raw.replace("\r\n", "\n")
    if t.count(OLD) != 1:
        sys.exit("ehci_irq: quiesce anchor found %d times" % t.count(OLD))
    t = t.replace(OLD, NEW)
    if crlf:
        t = t.replace("\n", "\r\n")
    path.write_bytes(t.encode("utf-8", "surrogateescape"))
    print("ehci_irq: ok")


if __name__ == "__main__":
    main()
