#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""SWITCH_WOA: show EHC0 to Windows when UEFI fell back from xHCI to EHCI (no XUSB firmware, xHCI failure).

EHC0 is built hidden (Name (ESTA, 0x10)). UsbPowerAuditDxe sets it to 0x0F only after EhciDxeTegra really
started, because Windows must not touch a USB1 block that UEFI never clocked.
usage: ehci_fallback_acpi.py <NintendoSwitchPkg>   (NOT TESTED ON HARDWARE)
"""
import re
import sys
from pathlib import Path

MARK = "WINX_EHCI_FALLBACK"
WOA = "defined(SWITCH_ACPI_XHCI_ENABLE) && defined(SWITCH_ACPI_SWOA_ENABLE)"

SHOW = r'''// WINX_EHCI_FALLBACK: same method as R389 (XSTA), for EHC0: AML 08 'ESTA' 0A 10 -> 0A 0F.
STATIC VOID WinxShowEhciToOs (VOID) {
  EFI_ACPI_2_0_ROOT_SYSTEM_DESCRIPTION_POINTER *Rsdp = NULL;
  EFI_ACPI_DESCRIPTION_HEADER *Xsdt, *Table, *Dsdt = NULL;
  EFI_ACPI_2_0_FIXED_ACPI_DESCRIPTION_TABLE *Fadt;
  CONST UINT8 Pattern[7] = { 0x08, 'E', 'S', 'T', 'A', 0x0A, 0x10 };
  UINT8 *Aml, Sum = 0;
  UINTN Entries, I;

  if (EFI_ERROR (EfiGetSystemConfigurationTable (&gEfiAcpi20TableGuid, (VOID **)&Rsdp)) || Rsdp == NULL ||
      Rsdp->XsdtAddress == 0) {
    Print (L"EHC0: no ACPI 2.0 RSDP/XSDT; left hidden\r\n");
    return;
  }
  Xsdt = (EFI_ACPI_DESCRIPTION_HEADER *)(UINTN)Rsdp->XsdtAddress;
  Entries = (Xsdt->Length - sizeof (*Xsdt)) / sizeof (UINT64);
  for (I = 0; I < Entries && Dsdt == NULL; ++I) {
    Table = (EFI_ACPI_DESCRIPTION_HEADER *)(UINTN)ReadUnaligned64 ((UINT64 *)((UINT8 *)Xsdt + sizeof (*Xsdt) + I * 8));
    if (Table->Signature == EFI_ACPI_2_0_FIXED_ACPI_DESCRIPTION_TABLE_SIGNATURE) {
      Fadt = (EFI_ACPI_2_0_FIXED_ACPI_DESCRIPTION_TABLE *)Table;
      Dsdt = (EFI_ACPI_DESCRIPTION_HEADER *)(UINTN)(Fadt->XDsdt != 0 ? Fadt->XDsdt : Fadt->Dsdt);
    }
  }
  if (Dsdt == NULL) {
    Print (L"EHC0: no DSDT; left hidden\r\n");
    return;
  }
  Aml = (UINT8 *)Dsdt;
  for (I = sizeof (*Dsdt); I + sizeof (Pattern) <= Dsdt->Length; ++I) {
    if (CompareMem (&Aml[I], Pattern, sizeof (Pattern)) == 0) {
      Aml[I + 6] = 0x0F;
      Dsdt->Checksum = 0;
      for (I = 0; I < Dsdt->Length; ++I) Sum = (UINT8)(Sum + Aml[I]);
      Dsdt->Checksum = (UINT8)(0 - Sum);
      Print (L"EHC0: EHCI fallback running, shown to the OS (DSDT patched)\r\n");
      return;
    }
  }
}

'''


def once(t, old, new):
    if t.count(old) != 1:
        sys.exit("ehci_fallback_acpi: found %d times: %r" % (t.count(old), old))
    return t.replace(old, new)


def edit(path, fn):
    raw = path.read_bytes().decode("utf-8", "surrogateescape")
    if MARK in raw:
        return
    crlf = "\r\n" in raw
    text = fn(raw.replace("\r\n", "\n"))
    if crlf:
        text = text.replace("\n", "\r\n")
    path.write_bytes(text.encode("utf-8", "surrogateescape"))


def dsdt(t):
    # XHC0 keeps its XSTA gate; the UBSL selector (xusbinit) is only for builds without SWOA.
    t = once(t, "#if defined(SWITCH_ACPI_XHCI_ENABLE) && defined(SWITCH_ACPI_EHCI_ENABLE)\n",
             "#if defined(SWITCH_ACPI_XHCI_ENABLE) && defined(SWITCH_ACPI_EHCI_ENABLE) && !defined(SWITCH_ACPI_SWOA_ENABLE)\n")
    start = t.index("        Device (EHC0)\n")
    head, ehc = t[:start], t[start:]
    ehc, n = re.subn(r"( +)Method \(_STA, 0, NotSerialized\)\n +\{\n#ifdef SWITCH_ACPI_USB_SELECT\n",
                     lambda m: ("#if %s\n%sName (ESTA, 0x10) // %s\n%sMethod (_STA, 0) { Return (ESTA) }\n#else\n"
                                % (WOA, m.group(1), MARK, m.group(1))) + m.group(0), ehc, count=1)
    if n != 1:
        sys.exit("ehci_fallback_acpi: EHC0 _STA not found")
    # USB1 DMA is not cache coherent (UEFI registers it as NonCoherent; XHC0 already says so)
    ehc = once(ehc, "            Name (_HRV, 2)\n", "            Name (_HRV, 2)\n            Name (_CCA, Zero)\n")
    ehc = once(ehc, "                Return (0x0F)\n#endif\n            }\n",
               "                Return (0x0F)\n#endif\n            }\n#endif\n")
    return head + ehc


def driver(t):
    t = once(t, "STATIC VOID R388PrintXusbClocks (CONST CHAR16 *Tag);\n",
             SHOW + "STATIC VOID R388PrintXusbClocks (CONST CHAR16 *Tag);\n")
    ok = 'Print (L"USB fallback active: EhciDxeTegra owns USB1 controller %p.\\r\\n", Controller);\n'
    return once(t, ok, ok + "  WinxShowEhciToOs ();\n")


def main():
    pkg = Path(sys.argv[1])
    edit(pkg / "AcpiTables/Dsdt/Dsdt.asl", dsdt)
    edit(pkg / "Drivers/UsbPowerAuditDxe/UsbPowerAudit.c", driver)
    print("ehci_fallback_acpi: ok")


if __name__ == "__main__":
    main()
