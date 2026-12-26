#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""SWITCH_WOA: without XUSB firmware, start the EHCI fallback right away instead of trying xHCI first.

Unpatched, the bring-up waits for a USB-C partner, sets VBUS, powers XUSB and only then finds that there is no
\\tegra21x_xusb_firmware. It also restores the BM92T/BQ values after EHCI has already started.
The rest of the board bring-up (CPU clock, fan, touch, sensors, ...) runs before this point and is kept.
usage: xusb_skip.py <NintendoSwitchPkg>   (NOT TESTED ON HARDWARE)
"""
import sys
from pathlib import Path

MARK = "WINX_XUSB_SKIP"

PROBE = r'''// WINX_XUSB_SKIP: same places AuditXusbFirmwareFile loads from; existence only.
STATIC BOOLEAN WinxXusbFirmwarePresent (VOID) {
  EFI_HANDLE *Handles = NULL;
  UINTN Count = 0, Index, Size = 0;
  VOID *Data = NULL;
  BOOLEAN Found = FALSE;

  if (!EFI_ERROR (GetSectionFromAnyFv (&mR362XusbFirmwareFileGuid, EFI_SECTION_RAW, 0, &Data, &Size))) {
    gBS->FreePool (Data);
    return TRUE;
  }
  if (EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiSimpleFileSystemProtocolGuid, NULL, &Count, &Handles))) {
    return FALSE;
  }
  for (Index = 0; Index < Count && !Found; ++Index) {
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
    EFI_FILE_PROTOCOL *Root, *File;
    if (EFI_ERROR (gBS->HandleProtocol (Handles[Index], &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs)) ||
        EFI_ERROR (Fs->OpenVolume (Fs, &Root))) {
      continue;
    }
    if (!EFI_ERROR (Root->Open (Root, &File, L"\\tegra21x_xusb_firmware", EFI_FILE_MODE_READ, 0))) {
      Found = TRUE;
      File->Close (File);
    }
    Root->Close (Root);
  }
  gBS->FreePool (Handles);
  return Found;
}

'''

SKIP = r'''  if (mR362Production && !WinxXusbFirmwarePresent ()) {   // WINX_XUSB_SKIP
    Print (L"No \\tegra21x_xusb_firmware: skipping xHCI, starting EHCI.\r\n");
    R288RestoreI2cController ();
    R362ActivateEhciFallback ();
    return;
  }
'''


def once(t, old, new):
    if t.count(old) != 1:
        sys.exit("xusb_skip: found %d times: %r" % (t.count(old), old))
    return t.replace(old, new)


def main():
    path = Path(sys.argv[1]) / "Drivers/UsbPowerAuditDxe/UsbPowerAudit.c"
    raw = path.read_bytes().decode("utf-8", "surrogateescape")
    if MARK in raw:
        return
    crlf = "\r\n" in raw
    t = raw.replace("\r\n", "\n")
    head = "STATIC VOID EFIAPI RunTestBody (EFI_EVENT Event, VOID *Context) {\n"
    t = once(t, head, PROBE + head)
    t = once(t, "  R386PrintGpioIrq ();\n", "  R386PrintGpioIrq ();\n" + SKIP)
    if crlf:
        t = t.replace("\n", "\r\n")
    path.write_bytes(t.encode("utf-8", "surrogateescape"))
    print("xusb_skip: ok")


if __name__ == "__main__":
    main()
