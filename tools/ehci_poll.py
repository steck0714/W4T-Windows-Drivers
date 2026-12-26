#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""EhciDxeTegra: make the bm92t36/bq24193 poll timer cheap.

It ran every 250 ms at TPL_CALLBACK with busy-wait I2C transfers (up to about 0.4 s for one failing read).
Now it runs every 1 s, and stops for good after 3 polls in a row that could not read the bm92t36.
usage: ehci_poll.py <NintendoSwitchPkg>   (NOT TESTED ON HARDWARE)
"""
import sys
from pathlib import Path

MARK = "WINX_EHCI_POLL"

OLD_TIMER = "    Bm92tCheck ();\n    UsbPowerWatch ();\n}\n"
NEW_TIMER = """    // WINX_EHCI_POLL: a dead I2C bus must not stall the whole firmware over and over.
    STATIC UINT32 Failures;
    UINT32        S1;

    if (Bm92tRead16 (0x03, &S1)) {
        if (++Failures >= 3) {
            gBS->SetTimer (Event, TimerCancel, 0);
        }
        return;
    }
    Failures = 0;
    Bm92tCheck ();
    UsbPowerWatch ();
}
"""
OLD_PERIOD = "2500 * 1000);   // every 250 ms\n"
NEW_PERIOD = "10000 * 1000);  // every 1 s (WINX_EHCI_POLL)\n"


def once(t, old, new):
    if t.count(old) != 1:
        sys.exit("ehci_poll: found %d times: %r" % (t.count(old), old))
    return t.replace(old, new)


def main():
    path = Path(sys.argv[1]) / "Drivers/EhciPciEmulationDxe/PciEmulation.c"
    raw = path.read_bytes().decode("utf-8", "surrogateescape")
    if MARK in raw:
        return
    crlf = "\r\n" in raw
    t = raw.replace("\r\n", "\n")
    t = once(t, OLD_TIMER, NEW_TIMER)
    t = once(t, OLD_PERIOD, NEW_PERIOD)
    if crlf:
        t = t.replace("\n", "\r\n")
    path.write_bytes(t.encode("utf-8", "surrogateescape"))
    print("ehci_poll: ok")


if __name__ == "__main__":
    main()
