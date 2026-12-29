#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""SWITCH_WOA xHCI path: keep watching the USB-C port after XUSB is up, as EhciDxeTegra does.

The bring-up ran once. A keyboard plugged in (or re-plugged) afterwards got no new VBUS setup.
This ports UsbPowerWatch from EhciDxeTegra (EhciPciEmulationDxe/PciEmulation.c): every 1 s sample the
bq24193 VBUS status and BM92T STATUS1; on a stable change set the boost and GPIO CC4 again and, if no USB
device is enumerated, cycle the xHCI USB2 port power. Stops after 3 failed I2C reads in a row.
usage: usb_hotplug.py <NintendoSwitchPkg>
Reported working on Erista (boot reaches Windows without a BSOD).
"""
import sys
from pathlib import Path

MARK = "WINX_USB_HOTPLUG"

WATCH = r'''
// WINX_USB_HOTPLUG: see tools/usb_hotplug.py.
STATIC VOID WinxUsbPortPowerCycle (VOID) {
  volatile UINT32 *Hcd = (volatile UINT32 *)XUSB_HCD_BASE;
  volatile UINT32 *PortSc = &Hcd[(0x20 + 0x400 + 0x10 * 4) / 4];   // P5 = USB2-0, the Type-C port
  CONST UINT32 Keep = 0x0E00C000U;          // wake enables, port indicator; no write-1-to-clear bits, no PED
  UINT32 V = *PortSc;

  if (V == 0xFFFFFFFFU) return;
  *PortSc = V & Keep;                       // PP = 0
  gBS->Stall (150 * 1000);
  *PortSc = (V & Keep) | (1U << 9);         // PP = 1
}

STATIC VOID WinxUsbVbus (BOOLEAN On) {
  UINT32 S = 0;
  UINT8 Pwr = 0;

  *(volatile UINT32 *)(PINMUX_BASE + PINMUX_USB_VBUS_EN0) = (1U << 8) | 1U;
  if (!On) R366GpioSet (GPIO_PCC_OFFSET, GPIO_OUT, 4, FALSE);
  if (R288Read8 (BQ_ADDR, BQ_PWR_ON, &Pwr, &S)) {
    Pwr = (UINT8)((Pwr & ~BQ_CHARGE_MODE_MASK) | (On ? BQ_VBUS_MODE : BQ_CHARGE_MODE));
    R288Write8 (BQ_ADDR, BQ_PWR_ON, Pwr, &S);
  }
  if (On) R366GpioSet (GPIO_PCC_OFFSET, GPIO_OUT, 4, TRUE);
  R366GpioSet (GPIO_PCC_OFFSET, GPIO_OE, 4, TRUE);
  R366GpioSet (GPIO_PCC_OFFSET, GPIO_CNF, 4, TRUE);
}

STATIC VOID EFIAPI WinxUsbWatch (EFI_EVENT Event, VOID *Context) {
  STATIC UINT32 Stable = 0xFFFFFFFFU, Seen = 0, SeenN = 0, Failures = 0, Resets = 0;
  volatile UINT32 *B = (volatile UINT32 *)BASE_ADDR;
  EFI_HANDLE *Handles = NULL;
  UINTN Count = 0;
  UINT32 S = 0, Sig;
  UINT16 St1 = 0;
  UINT8 Sys = 0;
  BOOLEAN Ok, Changed = FALSE, External = FALSE;

  R288SaveI2cController (B);
  i2c_init (I2C_1);
  B[CNFG] |= 0x400U;
  Ok = R288LoadI2cConfig () && R288Read8 (BQ_ADDR, BQ_SYS_STAT, &Sys, &S) && R288Read16 (BM_STATUS1, &St1, &S);
  if (!Ok) {
    if (++Failures >= 3) gBS->SetTimer (Event, TimerCancel, 0);
    R288RestoreI2cController ();
    return;
  }
  Failures = 0;
  // BM92T in error (no insert, error bits set): software reset, as Bm92tCheck does.
  if ((St1 & 3U) != 0 && (St1 & BM_INSERT) == 0 && Resets < 3) {
    Resets++;
    R288Write16 (BM_COMMAND, 0x0D0DU, &S);
    gBS->Stall (33000);
  }
  Sig = (UINT32)(Sys & 0xC4U) | ((UINT32)(St1 & 0x1083U) << 8);
  if (Stable == 0xFFFFFFFFU) {
    Stable = Seen = Sig;
  } else if (Sig == Stable) {
    Seen = Sig;
    SeenN = 0;
  } else if (Sig != Seen) {
    Seen = Sig;
    SeenN = 1;
  } else if (++SeenN >= 2) {
    Stable = Sig;
    SeenN = 0;
    Changed = TRUE;
    External = (Sys >> 6) == 1 || (Sys >> 6) == 2;   // someone else feeds VBUS: never boost against it
    WinxUsbVbus (!External);
  }
  R288RestoreI2cController ();

  if (Changed) {
    // Only when nothing is enumerated: never pull a working stick or keyboard.
    if (EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiUsbIoProtocolGuid, NULL, &Count, &Handles))) {
      WinxUsbPortPowerCycle ();
    } else {
      gBS->FreePool (Handles);
    }
  }
}

STATIC VOID WinxStartUsbWatch (VOID) {
  EFI_EVENT Event;
  if (!EFI_ERROR (gBS->CreateEvent (EVT_TIMER | EVT_NOTIFY_SIGNAL, TPL_CALLBACK, WinxUsbWatch, NULL, &Event))) {
    gBS->SetTimer (Event, TimerPeriodic, 10ULL * 1000ULL * 1000ULL);
  }
}
'''


def once(t, old, new):
    if t.count(old) != 1:
        sys.exit("usb_hotplug: found %d times: %r" % (t.count(old), old))
    return t.replace(old, new)


def main():
    path = Path(sys.argv[1]) / "Drivers/UsbPowerAuditDxe/UsbPowerAudit.c"
    raw = path.read_bytes().decode("utf-8", "surrogateescape")
    if MARK in raw:
        return
    crlf = "\r\n" in raw
    t = raw.replace("\r\n", "\n")
    end = 'else Print (L"R363 %s I2C packet mode FAIL\\r\\n", Tag);\n  R288RestoreI2cController ();\n}\n'
    t = once(t, end, end + WATCH)
    res = '    Print (L" R363 RESULT: XUSB running, stock XhciDxe/UsbBus/UsbMassStorage connected\\r\\n");\n'
    t = once(t, res, "    WinxStartUsbWatch ();   // " + MARK + "\n" + res)
    if crlf:
        t = t.replace("\n", "\r\n")
    path.write_bytes(t.encode("utf-8", "surrogateescape"))
    print("usb_hotplug: ok")


if __name__ == "__main__":
    main()
