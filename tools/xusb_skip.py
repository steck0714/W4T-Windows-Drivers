#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""SWITCH_WOA: without XUSB firmware, start the EHCI fallback right away instead of trying xHCI first.

Unpatched, the bring-up waits for a USB-C partner, sets VBUS, powers XUSB and only then finds that there is no
\\tegra21x_xusb_firmware. It also restores the BM92T/BQ values after EHCI has already started.
The rest of the board bring-up (CPU clock, fan, touch, sensors, ...) runs before this point and is kept.
While EHCI runs, the SD card is checked every 3 s (up to 40 times, stopped at ReadyToBoot). If the firmware shows
up, EHCI is disconnected and unregistered, EHC0 is hidden again, and the xHCI part of the bring-up runs.
If xHCI then fails, the normal fallback registers EHCI again.
usage: xusb_skip.py <NintendoSwitchPkg>   (NOT TESTED ON HARDWARE)
"""
import sys
from pathlib import Path

MARK = "WINX_XUSB_SKIP"

PROBE = r'''// WINX_XUSB_SKIP: same places AuditXusbFirmwareFile loads from; existence only.
STATIC BOOLEAN WinxXusbFirmwarePresent (BOOLEAN SkipUsb) {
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
    if (SkipUsb) {
      EFI_DEVICE_PATH_PROTOCOL *Node = DevicePathFromHandle (Handles[Index]);
      while (Node != NULL && !IsDevicePathEnd (Node) &&
             !(DevicePathType (Node) == MESSAGING_DEVICE_PATH && DevicePathSubType (Node) == MSG_USB_DP)) {
        Node = NextDevicePathNode (Node);
      }
      if (Node != NULL && !IsDevicePathEnd (Node)) {
        Root->Close (Root);
        continue;
      }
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

STATIC BOOLEAN   mWinxRetry;
STATIC UINTN     mWinxRetryCount;
STATIC EFI_EVENT mWinxRetryEvent;
STATIC EFI_EVENT mWinxBootEvent;
STATIC VOID EFIAPI RunTestBody (EFI_EVENT Event, VOID *Context);

STATIC VOID WinxStopRetry (VOID) {
  if (mWinxRetryEvent != NULL) {
    gBS->CloseEvent (mWinxRetryEvent);
    mWinxRetryEvent = NULL;
  }
}

STATIC VOID EFIAPI WinxOnReadyToBoot (EFI_EVENT Event, VOID *Context) {
  WinxStopRetry ();   // never switch controllers under an OS loader
}

// Undo WinxShowEhciToOs: AML 08 'ESTA' 0A 0F -> 0A 10.
STATIC VOID WinxHideEhciFromOs (VOID) {
  EFI_ACPI_2_0_ROOT_SYSTEM_DESCRIPTION_POINTER *Rsdp = NULL;
  EFI_ACPI_DESCRIPTION_HEADER *Xsdt, *Table, *Dsdt = NULL;
  CONST UINT8 Pattern[7] = { 0x08, 'E', 'S', 'T', 'A', 0x0A, 0x0F };
  UINT8 *Aml, Sum = 0;
  UINTN Entries, I;

  if (EFI_ERROR (EfiGetSystemConfigurationTable (&gEfiAcpi20TableGuid, (VOID **)&Rsdp)) || Rsdp == NULL ||
      Rsdp->XsdtAddress == 0) {
    return;
  }
  Xsdt = (EFI_ACPI_DESCRIPTION_HEADER *)(UINTN)Rsdp->XsdtAddress;
  Entries = (Xsdt->Length - sizeof (*Xsdt)) / sizeof (UINT64);
  for (I = 0; I < Entries && Dsdt == NULL; ++I) {
    Table = (EFI_ACPI_DESCRIPTION_HEADER *)(UINTN)ReadUnaligned64 ((UINT64 *)((UINT8 *)Xsdt + sizeof (*Xsdt) + I * 8));
    if (Table->Signature == EFI_ACPI_2_0_FIXED_ACPI_DESCRIPTION_TABLE_SIGNATURE) {
      EFI_ACPI_2_0_FIXED_ACPI_DESCRIPTION_TABLE *Fadt = (VOID *)Table;
      Dsdt = (EFI_ACPI_DESCRIPTION_HEADER *)(UINTN)(Fadt->XDsdt != 0 ? Fadt->XDsdt : Fadt->Dsdt);
    }
  }
  if (Dsdt == NULL) {
    return;
  }
  Aml = (UINT8 *)Dsdt;
  for (I = sizeof (*Dsdt); I + sizeof (Pattern) <= Dsdt->Length; ++I) {
    if (CompareMem (&Aml[I], Pattern, sizeof (Pattern)) == 0) {
      Aml[I + 6] = 0x10;
      Dsdt->Checksum = 0;
      for (I = 0; I < Dsdt->Length; ++I) Sum = (UINT8)(Sum + Aml[I]);
      Dsdt->Checksum = (UINT8)(0 - Sum);
      return;
    }
  }
}

// Disconnect the fallback EHCI and remove its registration, so that "connect -r" cannot start it again.
STATIC BOOLEAN WinxStopEhci (VOID) {
  EFI_HANDLE *Handles = NULL;
  UINTN Count = 0, Index;
  BOOLEAN Stopped = TRUE;

  if (EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEdkiiNonDiscoverableDeviceProtocolGuid, NULL,
                                          &Count, &Handles))) {
    return TRUE;
  }
  for (Index = 0; Index < Count && Stopped; ++Index) {
    NON_DISCOVERABLE_DEVICE *Device;
    VOID *Usb2Hc;
    if (EFI_ERROR (gBS->HandleProtocol (Handles[Index], &gEdkiiNonDiscoverableDeviceProtocolGuid, (VOID **)&Device)) ||
        !CompareGuid (Device->Type, &gEdkiiNonDiscoverableEhciDeviceGuid)) {
      continue;
    }
    if (!EFI_ERROR (gBS->HandleProtocol (Handles[Index], &gEfiUsb2HcProtocolGuid, &Usb2Hc)) &&
        EFI_ERROR (gBS->DisconnectController (Handles[Index], NULL, NULL))) {
      Stopped = FALSE;
    } else if (EFI_ERROR (gBS->UninstallProtocolInterface (Handles[Index], &gEdkiiNonDiscoverableDeviceProtocolGuid,
                                                           Device))) {
      gBS->ConnectController (Handles[Index], NULL, NULL, TRUE);
      Stopped = FALSE;
    }
  }
  gBS->FreePool (Handles);
  return Stopped;
}

STATIC VOID EFIAPI WinxRetryXhci (EFI_EVENT Event, VOID *Context) {
  if (!WinxXusbFirmwarePresent (TRUE)) {
    if (++mWinxRetryCount >= 40) WinxStopRetry ();
    return;
  }
  Print (L"\\tegra21x_xusb_firmware found: stopping EHCI, switching to xHCI.\r\n");
  if (!WinxStopEhci ()) {
    Print (L"EHCI did not stop; keeping EHCI.\r\n");
    WinxStopRetry ();
    return;
  }
  WinxHideEhciFromOs ();
  mWinxRetry = TRUE;
  mWinxRetryEvent = NULL;           // RunTestBody closes the event
  RunTestBody (Event, Context);
  if (!mR362Attached) {
    R362ActivateEhciFallback ();    // every failure path must leave a working USB keyboard
  }
}

'''

SKIP = r'''  if (mR362Production && !WinxXusbFirmwarePresent (FALSE)) {   // WINX_XUSB_SKIP
    Print (L"No \\tegra21x_xusb_firmware: skipping xHCI, starting EHCI.\r\n");
    R288RestoreI2cController ();
    if (!EFI_ERROR (R362ActivateEhciFallback ()) &&
        !EFI_ERROR (gBS->CreateEvent (EVT_TIMER | EVT_NOTIFY_SIGNAL, TPL_CALLBACK, WinxRetryXhci, St,
                                      &mWinxRetryEvent))) {
      EfiCreateEventReadyToBootEx (TPL_CALLBACK, WinxOnReadyToBoot, NULL, &mWinxBootEvent);
      gBS->SetTimer (mWinxRetryEvent, TimerPeriodic, 3ULL * 10000000ULL);
    }
    return;
  }
'''


RESET = r'''    *Controller = NULL;
    if (mEhciFallbackActive) {   // WINX_XUSB_SKIP: the registration may have been removed for a switch to xHCI
        {
            VOID *Device;
            if (EFI_ERROR (gBS->HandleProtocol (mEhciFallbackController, &gEdkiiNonDiscoverableDeviceProtocolGuid,
                                                &Device))) {
                mEhciFallbackActive = FALSE;
                mEhciFallbackController = NULL;
                if (mUsbQuiesceEvent != NULL) {
                    gBS->CloseEvent (mUsbQuiesceEvent);
                    mUsbQuiesceEvent = NULL;
                }
            }
        }
    }
    if (mEhciFallbackActive) {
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
    # the retry must not repeat the board init that already ran (audio protocol, clocks, fan, ...)
    t = once(t, "  R364RaiseCpuClock ();\n", "  if (!mWinxRetry) {\n  R364RaiseCpuClock ();\n")
    t = once(t, "  R386PrintGpioIrq ();\n", "  R386PrintGpioIrq ();\n  }\n" + SKIP)
    t = t.replace("#include <", "#include <Library/DevicePathLib.h>\n#include <Protocol/NonDiscoverableDevice.h>\n#include <", 1)
    if crlf:
        t = t.replace("\n", "\r\n")
    path.write_bytes(t.encode("utf-8", "surrogateescape"))
    path = Path(sys.argv[1]) / "Drivers/EhciPciEmulationDxe/PciEmulation.c"
    raw = path.read_bytes().decode("utf-8", "surrogateescape")
    crlf = "\r\n" in raw
    t = raw.replace("\r\n", "\n")
    t = once(t, "    *Controller = NULL;\n    if (mEhciFallbackActive) {\n", RESET)
    if crlf:
        t = t.replace("\n", "\r\n")
    path.write_bytes(t.encode("utf-8", "surrogateescape"))
    print("xusb_skip: ok")


if __name__ == "__main__":
    main()
