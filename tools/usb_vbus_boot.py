#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""SWITCH_WOA xHCI path: supply VBUS at boot even when nothing is plugged in, as EhciDxeTegra does.

R378 left VBUS off when no partner was found, so a keyboard plugged in after those 10 s had no power in UEFI,
nor in Windows until switchbattery.sys was installed. Now the boost is turned on unless the charger already
sees external input. switchbattery.sys starts in the "host" state from this and takes the role over.
Also keep VBUS / BM92T settings when xHCI failed and the EHCI fallback is already running (they were restored,
which cut the keyboard's power under the fallback).
usage: usb_vbus_boot.py <NintendoSwitchPkg>   (NOT TESTED ON HARDWARE)
"""
import sys
from pathlib import Path

MARK = "WINX_VBUS_BOOT"


def once(t, old, new):
    if t.count(old) != 1:
        sys.exit("usb_vbus_boot: found %d times: %r" % (t.count(old), old))
    return t.replace(old, new)


OLD_R378 = r'''    Print (L"R378 no partner after %u s: XUSB host without VBUS; Windows handles hot-plug.\r\n",
           (UINT32)R288_HOST_POLLS);
    mR378NoPartner = TRUE;
    R363DisableBqWatchdog ();
    goto R363PathSetup;
  }
  Print (L"Stable BM92T host state: PASS.\r\n");
'''

NEW_R378 = r'''    mR378NoPartner = TRUE;
    // WINX_VBUS_BOOT: VBUS_STAT 1 = USB host, 2 = adapter: someone else feeds VBUS, never boost against it.
    if (!R288Read8 (BQ_ADDR, BQ_SYS_STAT, &BqSys, &S) || (BqSys >> 6) == 1 || (BqSys >> 6) == 2) {
      Print (L"R378 no partner, external input or charger unreadable (REG08=%02x): VBUS left off.\r\n", BqSys);
      R363DisableBqWatchdog ();
      goto R363PathSetup;
    }
    Print (L"R378 no partner after %u s: VBUS on anyway, for a keyboard plugged in later.\r\n",
           (UINT32)R288_HOST_POLLS);
  } else {
    Print (L"Stable BM92T host state: PASS.\r\n");
  }
'''


def main():
    path = Path(sys.argv[1]) / "Drivers/UsbPowerAuditDxe/UsbPowerAudit.c"
    raw = path.read_bytes().decode("utf-8", "surrogateescape")
    if MARK in raw:
        return
    crlf = "\r\n" in raw
    t = raw.replace("\r\n", "\n")

    t = once(t, OLD_R378, NEW_R378)
    t = once(t, 'L" nothing attached: VBUS off, path=PASS', 'L" nothing attached at boot, path=PASS')

    # Remember that the EHCI fallback owns the port now.
    head = "STATIC\nEFI_STATUS\nR362ActivateEhciFallback (\n"
    if t.count(head) == 2:      # forward declaration + definition
        i = t.rindex(head)
    else:
        i = t.index(head)
    t = t[:i] + "STATIC BOOLEAN mWinxEhciActive;   // " + MARK + "\n\n" + t[i:]
    ok = 'Print (L"USB fallback active: EhciDxeTegra owns USB1 controller %p.\\r\\n", Controller);\n'
    t = once(t, ok, ok + "  mWinxEhciActive = TRUE;\n")
    t = once(t, "  if (BqWriteAttempted) {\n    Print (L\"Restoring BQ",
             "  if (BqWriteAttempted && !mWinxEhciActive) {\n    Print (L\"Restoring BQ")
    t = once(t, "  if (ConfigSaved && ConfigWriteAttempted) {\n",
             "  if (ConfigSaved && ConfigWriteAttempted && !mWinxEhciActive) {\n")
    t = once(t, "  if (VendorSaved && VendorWriteAttempted) {\n",
             "  if (VendorSaved && VendorWriteAttempted && !mWinxEhciActive) {\n")

    if crlf:
        t = t.replace("\n", "\r\n")
    path.write_bytes(t.encode("utf-8", "surrogateescape"))
    print("usb_vbus_boot: ok")


if __name__ == "__main__":
    main()
