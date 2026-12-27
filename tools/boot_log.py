#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""--boot-log: append every Print of UsbPowerAudit.c to \\winx-boot.log on the SD card, one flushed line at a time.

The console is unchanged (and stays quiet without --verbose-init). Slows the boot; for diagnosis only.
usage: boot_log.py <NintendoSwitchPkg>
"""
import sys
from pathlib import Path

MARK = "WINX_BOOT_LOG"
ANCHOR = '#include "WinXAudioOutput.h"\n'

BLOCK = r'''
// WINX_BOOT_LOG
#include <Protocol/SimpleFileSystem.h>

STATIC EFI_FILE_PROTOCOL *WinxLogRoot (VOID) {
  STATIC EFI_HANDLE Chosen;
  EFI_HANDLE *Handles = NULL;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_FILE_PROTOCOL *Root, *Probe;
  UINTN Count = 0, I, P;
  CONST CHAR16 *Marks[2] = { L"\\tegra21x_xusb_firmware", L"\\bootloader" };

  if (Chosen == NULL) {
    if (EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiSimpleFileSystemProtocolGuid, NULL, &Count, &Handles))) {
      return NULL;
    }
    // the volume that holds the firmware or hekate's folder (the FAT partition of the SD card)
    for (I = 0; I < Count && Chosen == NULL; ++I) {
      if (EFI_ERROR (gBS->HandleProtocol (Handles[I], &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs)) ||
          EFI_ERROR (Fs->OpenVolume (Fs, &Root))) {
        continue;
      }
      for (P = 0; P < 2 && Chosen == NULL; ++P) {
        if (!EFI_ERROR (Root->Open (Root, &Probe, (CHAR16 *)Marks[P], EFI_FILE_MODE_READ, 0))) {
          Probe->Close (Probe);
          Chosen = Handles[I];
        }
      }
      Root->Close (Root);
    }
    FreePool (Handles);
  }
  if (Chosen == NULL ||
      EFI_ERROR (gBS->HandleProtocol (Chosen, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs)) ||
      EFI_ERROR (Fs->OpenVolume (Fs, &Root))) {
    return NULL;
  }
  return Root;
}

STATIC VOID WinxLogWrite (CONST CHAR16 *Text) {
  STATIC BOOLEAN Busy;
  EFI_FILE_PROTOCOL *Root, *File;
  CHAR8 Line[512];
  UINTN Length;
  EFI_TPL Tpl = gBS->RaiseTPL (TPL_HIGH_LEVEL);

  gBS->RestoreTPL (Tpl);
  if (Busy || Tpl > TPL_CALLBACK) {   // file I/O is not allowed above TPL_CALLBACK
    return;
  }
  Busy = TRUE;
  for (Length = 0; Length < sizeof Line && Text[Length] != 0; ++Length) {
    Line[Length] = (Text[Length] < 0x80) ? (CHAR8)Text[Length] : '?';
  }
  Root = WinxLogRoot ();
  if (Root != NULL) {
    if (!EFI_ERROR (Root->Open (Root, &File, L"\\winx-boot.log",
                                EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0))) {
      File->SetPosition (File, MAX_UINT64);
      File->Write (File, &Length, Line);
      File->Close (File);
    }
    Root->Close (Root);
  }
  Busy = FALSE;
}

STATIC UINTN EFIAPI WinxLogPrint (CONST CHAR16 *Format, ...) {
  CHAR16 Text[512];
  VA_LIST Args;

  VA_START (Args, Format);
  UnicodeVSPrint (Text, sizeof Text, Format, Args);
  VA_END (Args);
  WinxLogWrite (Text);
  return Print (L"%s", Text);
}
#define Print(...) WinxLogPrint (__VA_ARGS__)
'''


def main():
    path = Path(sys.argv[1]) / "Drivers/UsbPowerAuditDxe/UsbPowerAudit.c"
    raw = path.read_bytes().decode("utf-8", "surrogateescape")
    if MARK in raw:
        print("boot_log: already present")
        return
    crlf = "\r\n" in raw
    t = raw.replace("\r\n", "\n")
    if t.count(ANCHOR) != 1:
        sys.exit("boot_log: anchor found %d times" % t.count(ANCHOR))
    if "#include <Library/MemoryAllocationLib.h>" not in t:
        BLOCK_ = "#include <Library/MemoryAllocationLib.h>\n" + BLOCK
    else:
        BLOCK_ = BLOCK
    t = t.replace(ANCHOR, ANCHOR + BLOCK_)
    if crlf:
        t = t.replace("\n", "\r\n")
    path.write_bytes(t.encode("utf-8", "surrogateescape"))
    print("boot_log: ok")


if __name__ == "__main__":
    main()
