#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Erista: hayato41200's three USB fixes for the hekate boot chain (R412H, R413H, R414H).

Taken from hayato41200/Windows-for-Switch commit 5249fdb (GPL-2.0), Drivers/UsbPowerAuditDxe/UsbPowerAudit.c.
They run only before the xHCI bring-up (in the EHCI path they made USB input slow): start PLLU if the previous loader did not,
release the XUSB_PADCTL reset, and power-gate the XUSB partitions that hekate leaves on.
usage: hekate_usb.py <NintendoSwitchPkg>   (NOT TESTED ON HARDWARE)
"""
import sys
from pathlib import Path

MARK = "R414GateIdleXusbPartitions"
ANCHOR = "STATIC BOOLEAN RemovePartitionClamp (UINT32 Id) {\n"

BLOCK = r'''// WINX_HEKATE_USB
// R412: hekate (L4T launcher) chain. coreboot's clock_init() runs init_pllu()
// and init_utmip_pll() on every boot (soc/nvidia/tegra210/clock.c); hekate
// enables PLLU only for its own USB gadget mode and never programs the UTMIP
// PLL. The XUSB bring-up below requires PLLU enabled+locked (R243 baseline)
// and was skipped after hekate, with Windows then meeting XHC0 un-started.
// Show the state the previous loader left, and when PLLU is not running,
// repeat coreboot's init_pllu (38.4 MHz OSC: N=25 M=2 P=1, lock enable,
// bounded lock wait). In the hekate build also apply coreboot's UTMIP PLL
// CFG1/CFG2 values. The coreboot chain finds PLLU locked and is unchanged.
#define R412_CAR_OSC_CTRL      0x050U
#define R412_CAR_EMC_SRC       0x19CU
#define R412_CAR_PLLU_BASE     0x0C0U
#define R412_CAR_PLLU_OUTA     0x0C4U
#define R412_CAR_PLLU_MISC     0x0CCU
#define R412_CAR_UTMIP_CFG0    0x480U
#define R412_CAR_UTMIP_CFG1    0x484U
#define R412_CAR_UTMIP_CFG2    0x488U
#define R412_CAR_UTMIPLL_HWPD  0x52CU
#define R412_PLL_ENABLE        (1U << 30)
#define R412_PLL_LOCK          (1U << 27)
#define R412_PLL_BYPASS        (1U << 31)
#define R412_PLLU_IDDQ         (1U << 31)
#define R412_PLLU_LOCK_ENABLE  (1U << 29)
#define R412_OSC_FREQ_38P4     5U

STATIC UINT32 mR412PlluAtStart, mR412PlluAfter;
STATIC BOOLEAN mR412PlluStarted, mR412UtmipSet;
#define R413_CAR_RST_DEVICES_W   0x35CU
#define R413_CAR_RST_DEV_W_CLR   0x43CU
#define R413_RST_W_XUSB_PADCTL   (1U << 14)
STATIC UINT32 mR413RstWAtStart;
STATIC BOOLEAN mR413PadctlReleased;

// R414: coreboot power-gates XUSBA/XUSBB/XUSBC on every boot
// (mainboard powergate_unused_partitions); hekate leaves them powered. The
// R243 baseline needs them off (R413H: PG=3FFEC14D, Gate=R243-BASELINE). Gate
// them the way coreboot does, only while host, device and SuperSpeed are all
// in reset with their clocks off (nothing is using them). No change on the
// coreboot chain, where they are already off.
STATIC UINT32 mR414PgAtStart;
STATIC BOOLEAN mR414Gated, mR414GateFail;
STATIC VOID R414GateIdleXusbPartitions (VOID) {
  volatile UINT32 *Car = (volatile UINT32 *)CAR_BASE;
  volatile UINT32 *Pmc = (volatile UINT32 *)PMC_BASE;
  CONST UINT32 Domains = (1U << 20) | (1U << 21) | (1U << 22);
  CONST UINT32 UBits = (1U << 25) | (1U << 31);   // XUSB host, XUSB device
  CONST UINT32 SsBit = 1U << 28, XusbGate = 1U << 15;
  UINT32 ClkU = Car[0x018 / 4], RstU = Car[0x00C / 4], ClkW = Car[0x364 / 4], RstW = Car[0x35C / 4];

  mR414PgAtStart = Pmc[0x038 / 4];
  if ((mR414PgAtStart & Domains) == 0) return;
  if ((ClkU & UBits) != 0 || (RstU & UBits) != UBits ||
      (ClkW & (SsBit | XusbGate)) != 0 || (RstW & SsBit) == 0) {
    Print (L"R414 XUSB partitions on (PG=%08x) but XUSB is in use (CLK_U/RST_U=%08x/%08x CLK_W/RST_W=%08x/%08x); left on\r\n",
           mR414PgAtStart, ClkU, RstU, ClkW, RstW);
    return;
  }
  // Dependents first: XUSBC (host), XUSBB (device), then XUSBA.
  mR414GateFail = !SetPowerPartition (22, FALSE) || !SetPowerPartition (21, FALSE) ||
                  !SetPowerPartition (20, FALSE);
  mR414Gated = TRUE;
  Print (L"R414 XUSB partitions left on by the previous loader: PG %08x -> %08x (%s)\r\n",
         mR414PgAtStart, Pmc[0x038 / 4], mR414GateFail ? L"GATE TIMEOUT" : L"gated as coreboot does");
}

STATIC VOID R412PrintUsbPll (CONST CHAR16 *Tag) {
  volatile UINT32 *Car = (volatile UINT32 *)CAR_BASE;
  // EMC = DRAM clock source/divider (hekate hands over at 204 MHz).
  Print (L"R412 %s: OSC=%08x EMC=%08x RST_W=%08x PLLU=%08x/%08x/%08x UTMIP=%08x/%08x/%08x HWPD=%08x\r\n", Tag,
         Car[R412_CAR_OSC_CTRL / 4], Car[R412_CAR_EMC_SRC / 4], Car[0x35CU / 4],
         Car[R412_CAR_PLLU_BASE / 4], Car[R412_CAR_PLLU_OUTA / 4],
         Car[R412_CAR_PLLU_MISC / 4], Car[R412_CAR_UTMIP_CFG0 / 4], Car[R412_CAR_UTMIP_CFG1 / 4],
         Car[R412_CAR_UTMIP_CFG2 / 4], Car[R412_CAR_UTMIPLL_HWPD / 4]);
}

STATIC VOID R412PrepareUsbPll (VOID) {
  volatile UINT32 *Car = (volatile UINT32 *)CAR_BASE;
  UINT32 Osc = Car[R412_CAR_OSC_CTRL / 4];
  UINT32 OscBits = (Osc >> 28) & 0xFU, PreDiv = (Osc >> 26) & 3U;
  UINT32 Khz, Dividers, Cfg1, Cfg2;
  UINTN I;

  mR412PlluAtStart = Car[R412_CAR_PLLU_BASE / 4];
  R412PrintUsbPll (L"start");
  // R413: hekate puts XUSB_PADCTL back in reset when its USB code ends
  // (bdk usbd.c/xusbd.c: RST_DEV_W_SET bit 14). The first PADCTL read in
  // R295BeginLinuxMatchedPath (0x7009F004) then raised an SError. Release it
  // as hekate and Linux do before touching the pads. The coreboot chain has
  // it released already and is unchanged.
  mR413RstWAtStart = Car[R413_CAR_RST_DEVICES_W / 4];
  if ((mR413RstWAtStart & R413_RST_W_XUSB_PADCTL) != 0) {
    Car[R413_CAR_RST_DEV_W_CLR / 4] = R413_RST_W_XUSB_PADCTL;
    gBS->Stall (2);
    mR413PadctlReleased = TRUE;
    Print (L"R413 XUSB_PADCTL was in reset (RST_W=%08x); released -> RST_W=%08x\r\n",
           mR413RstWAtStart, Car[R413_CAR_RST_DEVICES_W / 4]);
  }
  if (OscBits != R412_OSC_FREQ_38P4) {
    Print (L"R412 OSC freq code %u is not 38.4 MHz; PLLU/UTMIP left as found\r\n", OscBits);
    mR412PlluAfter = mR412PlluAtStart;
    return;
  }
  Khz = 38400U >> PreDiv;

  if ((mR412PlluAtStart & (R412_PLL_ENABLE | R412_PLL_LOCK)) != (R412_PLL_ENABLE | R412_PLL_LOCK)) {
    // coreboot init_pllu() + init_pll(PLLU_INDEX): PLLU(25, 2, 1) for 38.4 MHz.
    Dividers = (25U << 8) | (1U << 16) | 2U;
    Car[R412_CAR_PLLU_MISC / 4] &= ~R412_PLLU_IDDQ;
    gBS->Stall (5);
    Car[R412_CAR_PLLU_BASE / 4] = Dividers | R412_PLL_BYPASS;
    Car[R412_CAR_PLLU_MISC / 4] |= R412_PLLU_LOCK_ENABLE;
    Car[R412_CAR_PLLU_BASE / 4] = Dividers | R412_PLL_ENABLE;
    for (I = 0; I < 1000 && (Car[R412_CAR_PLLU_BASE / 4] & R412_PLL_LOCK) == 0; ++I) gBS->Stall (1);
    mR412PlluStarted = TRUE;
    Print (L"R412 PLLU was not running; started as coreboot does: %s after %u us\r\n",
           (Car[R412_CAR_PLLU_BASE / 4] & R412_PLL_LOCK) ? L"LOCKED" : L"NO LOCK", (UINT32)I);
  }

#if 1 // the Erista image here is always chain-loaded by hekate
  // coreboot init_utmip_pll(): phy_stb_ct = khz/300, phy_act_ct = khz/6400
  // (rounded up), PLLU enable/stable delays 0, force the PLL and samplers up.
  Cfg1 = (0U << 27) | (1U << 16) | (1U << 15) | ((Khz + 299U) / 300U);
  Cfg2 = (((Khz + 6399U) / 6400U) << 18) | (0U << 6) |
         (1U << 1) | (1U << 3) | (1U << 5) | (1U << 25);
  // R414: only when nobody set USB up. R413H found PLLU running with
  // hekate's own clock_enable_pllu() value (4BE11902) and its UTMIP PLL
  // settings; overwriting those with coreboot's is not what either chain does.
  if (mR412PlluStarted &&
      (Car[R412_CAR_UTMIP_CFG1 / 4] != Cfg1 || Car[R412_CAR_UTMIP_CFG2 / 4] != Cfg2)) {
    Car[R412_CAR_UTMIP_CFG1 / 4] = Cfg1;
    Car[R412_CAR_UTMIP_CFG2 / 4] = Cfg2;
    mR412UtmipSet = TRUE;
    Print (L"R412 UTMIP PLL CFG1/CFG2 set as coreboot does (pll input %u kHz)\r\n", Khz);
  }
#else
  (VOID)Cfg1; (VOID)Cfg2; (VOID)Khz;
#endif
  mR412PlluAfter = Car[R412_CAR_PLLU_BASE / 4];
  if (mR412PlluStarted || mR412UtmipSet) R412PrintUsbPll (L"after");
  R414GateIdleXusbPartitions ();
}

'''


def once(t, old, new):
    if t.count(old) != 1:
        sys.exit("hekate_usb: found %d times: %r" % (t.count(old), old))
    return t.replace(old, new)


def main():
    path = Path(sys.argv[1]) / "Drivers/UsbPowerAuditDxe/UsbPowerAudit.c"
    raw = path.read_bytes().decode("utf-8", "surrogateescape")
    if MARK in raw:
        print("hekate_usb: already present")
        return
    crlf = "\r\n" in raw
    t = raw.replace("\r\n", "\n")
    t = once(t, ANCHOR, BLOCK + ANCHOR)
    # xHCI path only: after xusb_skip.py's early EHCI return, so the firmware-less EHCI path is left alone
    skip = t.find("skipping xHCI, starting EHCI.")
    end = t.find("    return;\n  }\n", skip)
    if skip < 0 or end < 0:
        sys.exit("hekate_usb: run xusb_skip.py first")
    end += len("    return;\n  }\n")
    t = t[:end] + "  R412PrepareUsbPll ();   // WINX_HEKATE_USB\n" + t[end:]
    if crlf:
        t = t.replace("\n", "\r\n")
    path.write_bytes(t.encode("utf-8", "surrogateescape"))
    print("hekate_usb: ok")


if __name__ == "__main__":
    main()
