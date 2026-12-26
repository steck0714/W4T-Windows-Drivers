#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""SWITCH_WOA: run the board bring-up / xHCI start without drawing its log, and drop the periodic xHCI report.

The log is hundreds of lines on the software-rotated GOP console, and after a successful xHCI start a report
ran every 5 s (4 times) at TPL_CALLBACK. Both are diagnostics only. build.sh --verbose-init keeps them.
usage: xhci_quiet.py <NintendoSwitchPkg>   (NOT TESTED ON HARDWARE)
"""
import sys
from pathlib import Path

MARK = "WINX_XHCI_QUIET"
HEAD = "STATIC VOID EFIAPI RunTestBody (EFI_EVENT Event, VOID *Context) {\n"

WRAP = r'''// WINX_XHCI_QUIET: a console that discards everything while the bring-up runs (both the first run and the
// later EHCI -> xHCI switch go through RunTestBody).
STATIC EFI_STATUS EFIAPI QuietReset (EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, BOOLEAN Ext) { return EFI_SUCCESS; }
STATIC EFI_STATUS EFIAPI QuietString (EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, CHAR16 *Str) { return EFI_SUCCESS; }
STATIC EFI_STATUS EFIAPI QuietQuery (EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, UINTN Mode, UINTN *Cols, UINTN *Rows) {
  *Cols = 80; *Rows = 25; return (Mode == 0) ? EFI_SUCCESS : EFI_UNSUPPORTED;
}
STATIC EFI_STATUS EFIAPI QuietValue (EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, UINTN Value) { return EFI_SUCCESS; }
STATIC EFI_STATUS EFIAPI QuietClear (EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This) { return EFI_SUCCESS; }
STATIC EFI_STATUS EFIAPI QuietCursor (EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, UINTN C, UINTN R) { return EFI_SUCCESS; }
STATIC EFI_STATUS EFIAPI QuietEnable (EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, BOOLEAN V) { return EFI_SUCCESS; }
STATIC EFI_SIMPLE_TEXT_OUTPUT_MODE mQuietMode = { 1, 0, 0, 0, 0, FALSE };
STATIC EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL mQuietConOut = {
  QuietReset, QuietString, QuietString, QuietQuery, QuietValue, QuietValue, QuietClear, QuietCursor, QuietEnable,
  &mQuietMode
};

STATIC VOID EFIAPI WinxVerboseBody (EFI_EVENT Event, VOID *Context);

STATIC VOID EFIAPI RunTestBody (EFI_EVENT Event, VOID *Context) {
  EFI_SYSTEM_TABLE                *St = (EFI_SYSTEM_TABLE *)Context;
  EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *RealOut = St->ConOut;

  Print (L"Initializing board and USB...\r\n");
  St->ConOut = &mQuietConOut;
  WinxVerboseBody (Event, Context);
  St->ConOut = RealOut;
}

STATIC VOID EFIAPI WinxVerboseBody (EFI_EVENT Event, VOID *Context) {
'''

REPORT = "      gBS->SetTimer (mR362StatusEvent, TimerPeriodic, 5ULL * 1000ULL * 1000ULL * 10ULL);\n"


def once(t, old, new):
    if t.count(old) != 1:
        sys.exit("xhci_quiet: found %d times: %r" % (t.count(old), old))
    return t.replace(old, new)


def main():
    path = Path(sys.argv[1]) / "Drivers/UsbPowerAuditDxe/UsbPowerAudit.c"
    raw = path.read_bytes().decode("utf-8", "surrogateescape")
    if MARK in raw:
        return
    crlf = "\r\n" in raw
    t = raw.replace("\r\n", "\n")
    # the definition, not the forward declaration added by xusb_skip.py
    t = once(t, HEAD, WRAP)
    t = once(t, REPORT, "      // WINX_XHCI_QUIET: no periodic report (the event stays unarmed)\n")
    if crlf:
        t = t.replace("\n", "\r\n")
    path.write_bytes(t.encode("utf-8", "surrogateescape"))
    print("xhci_quiet: ok")


if __name__ == "__main__":
    main()
