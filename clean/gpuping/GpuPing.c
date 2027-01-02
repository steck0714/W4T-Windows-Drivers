/* SPDX-License-Identifier: GPL-2.0-only
 * UEFI front end of gpuping.c.  Shell:  GpuPing.efi      (checks only, changes nothing)
 *                                       GpuPing.efi go     (power the GPU, read BOOT_0, power it off again)
 *                                       GpuPing.efi info   (go + list the GPU's engines, read only)
 *                                       GpuPing.efi falcon (info + run our own program on the PMU Falcon)
 *                                       GpuPing.efi dump   (falcon + log the Falcon registers)
 *                                       GpuPing.efi fecs   (info + run our program on the graphics Falcons)
 *                                       GpuPing.efi ring   (initialise the register ring, then as fecs)
 *                                       GpuPing.efi mmio   (ring, then FECS/GPCCS access GPU registers)
 *                                       GpuPing.efi survey (ring, then read-only scan of the GPU register blocks)
 *                                       GpuPing.efi mc     (ring, then GPU reads of RAM with the MC error registers logged)
 *                                       GpuPing.efi dma    (256 byte PMU DMA, virtual then physical; dma.c)
 *                                       GpuPing.efi pmu    (PMU Falcon DMA state, nothing loaded; pmu.c)
 *                                       GpuPing.efi repeat (go, 10 times in a row)
 *                                       GpuPing.efi soc    (read-only look at display / Host1x / MC / power gates; GPU stays off)
 * Log: \GpuPing.txt on the volume the app was started from, flushed line by line. */
#include <Uefi.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/IoLib.h>
#include <Library/PrintLib.h>
#include <Library/BaseLib.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>
#include "gpuping.h"

#define I2C5            0x7000d000u
#define I2C_CNFG        0x00
#define I2C_ADDR0       0x04
#define I2C_DATA1       0x0c
#define I2C_STATUS      0x1c
#define I2C_LOAD        0x8c
#define CNFG_READ       (1u << 6)
#define CNFG_SEND       (1u << 9)
#define CNFG_NEW_FSM    (1u << 11)
#define CNFG_DEBOUNCE   (2u << 12)
#define LOAD_MSTR       (1u << 0)
#define LOAD_ALL        ((1u << 5) | (1u << 2) | LOAD_MSTR)   /* as hekate bdk/soc/i2c.c writes it */

static EFI_FILE_PROTOCOL *mLog;
static EFI_FILE_PROTOCOL *mModeLog;

/* One transfer of 1 or 2 bytes, normal (non packet) mode. */
static int Xfer(UINT32 Addr, UINT32 Cnfg)
{
  UINT32 I;
  MmioWrite32(I2C5 + I2C_ADDR0, Addr);
  MmioWrite32(I2C5 + I2C_CNFG, Cnfg);
  MmioWrite32(I2C5 + I2C_LOAD, LOAD_ALL);
  for (I = 0; I < 10000 && (MmioRead32(I2C5 + I2C_LOAD) & LOAD_MSTR); I++) gBS->Stall(1);
  if (I == 10000) return -1;
  MmioWrite32(I2C5 + I2C_CNFG, Cnfg | CNFG_SEND);
  gBS->Stall(20);
  for (I = 0; I < 10000 && (MmioRead32(I2C5 + I2C_STATUS) & 0x100); I++) gBS->Stall(1);
  return (I == 10000 || (MmioRead32(I2C5 + I2C_STATUS) & 0xf)) ? -1 : 0;
}

static int I2cRead(void *C, uint8_t Dev, uint8_t Reg, uint8_t *Value)
{
  EFI_TPL Old = gBS->RaiseTPL(TPL_NOTIFY);   /* keep the firmware's fan / PMIC timers off the bus */
  int R;
  MmioWrite32(I2C5 + I2C_DATA1, Reg);
  R = Xfer((UINT32)Dev << 1, CNFG_NEW_FSM | CNFG_DEBOUNCE);
  if (R == 0) R = Xfer(((UINT32)Dev << 1) | 1, CNFG_NEW_FSM | CNFG_DEBOUNCE | CNFG_READ);
  if (R == 0) *Value = (uint8_t)MmioRead32(I2C5 + I2C_DATA1);
  gBS->RestoreTPL(Old);
  return R;
}

static int I2cWrite(void *C, uint8_t Dev, uint8_t Reg, uint8_t Value)
{
  EFI_TPL Old = gBS->RaiseTPL(TPL_NOTIFY);
  int R;
  MmioWrite32(I2C5 + I2C_DATA1, (UINT32)Reg | ((UINT32)Value << 8));
  R = Xfer((UINT32)Dev << 1, CNFG_NEW_FSM | CNFG_DEBOUNCE | (1u << 1));   /* length 2 */
  gBS->RestoreTPL(Old);
  return R;
}

static uint32_t Rd32(void *C, uint32_t A) { return MmioRead32(A); }
static void Wr32(void *C, uint32_t A, uint32_t V) { MmioWrite32(A, V); MemoryFence(); }
static void Delay(void *C, uint32_t Us) { gBS->Stall(Us); }

/* Not CacheMaintenanceLib: MdePkg's AArch64 BaseCacheMaintenanceLib is ASSERT (FALSE) stubs, so in a RELEASE build it
 * cleaned nothing and the GPU and CPU saw stale data (12/25 logs: PRAMIN pages 0 of 16). Do the maintenance here. */
static void CleanInvalidate(const void *P, UINTN Length) {
  UINT64 Ctr;
  UINTN Line, A;
  __asm__ volatile ("mrs %0, ctr_el0" : "=r" (Ctr));
  Line = (UINTN)4 << ((Ctr >> 16) & 0xF);
  for (A = (UINTN)P & ~(Line - 1); A < (UINTN)P + Length; A += Line) __asm__ volatile ("dc civac, %0" :: "r" (A) : "memory");
  __asm__ volatile ("dsb sy" ::: "memory");
}

static VOID *mTestPage;
static void PageSync(void *C) { if (mTestPage) CleanInvalidate(mTestPage, 0x10000); }
static void Emit(CONST CHAR8 *Line);
static void Sync(void *C, volatile uint32_t *P) { CleanInvalidate((const void *)P, 0x10000); }

/* pramin: 64 KiB pages at fixed addresses spread over DRAM, so that runs can be compared. An address the firmware
 * does not have free is logged and skipped. The memory map is logged first, to explain the skips. */
static const UINT64 PraminAt[] = { 0x90000000, 0xC0000000, 0x100000000, 0x120000000, 0x140000000, 0x160000000,
  0x16E000000, 0x16E320000, 0x16E400000, 0x16E4E0000, 0x16E4C0000, 0x16E500000, 0x170000000, 0xFDFA0000 };
#define PRAMIN_PAGES (sizeof(PraminAt) / sizeof(PraminAt[0]))
static gp_page mPages[PRAMIN_PAGES];

static VOID LogMemoryMap(VOID)
{
  UINTN Size = 0, Key, Desc, Off;
  UINT32 Ver;
  UINT8 *Map = NULL;
  CHAR8 Line[160];
  if (gBS->GetMemoryMap(&Size, NULL, &Key, &Desc, &Ver) != EFI_BUFFER_TOO_SMALL) return;
  Size += 16 * Desc;
  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, Size, (VOID **)&Map))) return;
  if (!EFI_ERROR(gBS->GetMemoryMap(&Size, (EFI_MEMORY_DESCRIPTOR *)Map, &Key, &Desc, &Ver))) {
    for (Off = 0; Off < Size; Off += Desc) {
      EFI_MEMORY_DESCRIPTOR *D = (EFI_MEMORY_DESCRIPTOR *)(Map + Off);
      if (D->PhysicalStart < 0x80000000ULL || D->Type == EfiMemoryMappedIO) continue;
      AsciiSPrint(Line, sizeof(Line), "memmap: type %2d  start 0x%010lx  pages 0x%08lx\r\n", D->Type, D->PhysicalStart, D->NumberOfPages);
      Emit(Line);
    }
  }
  gBS->FreePool(Map);
}

static uint64_t Ticks(void *C) { uint64_t V; __asm__ volatile ("isb; mrs %0, cntpct_el0" : "=r" (V)); return V; }

static void Emit(CONST CHAR8 *Line)
{
  UINTN N = AsciiStrLen(Line);
  Print(L"%a", Line);
  if (mLog) { mLog->Write(mLog, &N, (VOID *)Line); mLog->Flush(mLog); }
  N = AsciiStrLen(Line);
  if (mModeLog) { mModeLog->Write(mModeLog, &N, (VOID *)Line); mModeLog->Flush(mModeLog); }
}

static void Log(void *C, const char *Msg, uint32_t V)
{
  CHAR8 Line[160];
  AsciiSPrint(Line, sizeof(Line), "%a : 0x%08x\r\n", Msg, V);
  Emit(Line);
}

static BOOLEAN HasArg(EFI_LOADED_IMAGE_PROTOCOL *Li, CONST CHAR16 *Arg)
{
  CONST CHAR16 *S = Li->LoadOptions;
  UINTN I, K, N = Li->LoadOptionsSize / sizeof(CHAR16), Len = StrLen(Arg);
  if (!S) return FALSE;
  for (I = 1; I + Len <= N; I++) {
    for (K = 0; K < Len && S[I + K] == Arg[K]; K++) {}
    if (S[I - 1] == L' ' && K == Len && (I + Len == N || S[I + Len] == 0 || S[I + Len] == L' ')) return TRUE;
  }
  return FALSE;
}

EFI_STATUS EFIAPI GpuPingMain(EFI_HANDLE Image, EFI_SYSTEM_TABLE *St)
{
  EFI_LOADED_IMAGE_PROTOCOL *Li;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_FILE_PROTOCOL *Root = NULL;
  gp_io Io = { NULL, Rd32, Wr32, I2cRead, I2cWrite, Delay, Log, NULL, 0, PageSync, Ticks, 0, NULL, 0, NULL, 0, NULL };
  EFI_PHYSICAL_ADDRESS Pages = 0, LowPages = 0;
  uint32_t Boot0;
  gp_result R;
  int Mode;
  CHAR8 Line[160];
  EFI_STATUS S = gBS->HandleProtocol(Image, &gEfiLoadedImageProtocolGuid, (VOID **)&Li);

  if (EFI_ERROR(S)) return S;
  if (!EFI_ERROR(gBS->HandleProtocol(Li->DeviceHandle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs)) &&
      !EFI_ERROR(Fs->OpenVolume(Fs, &Root))) {
    if (!EFI_ERROR(Root->Open(Root, &mLog, L"\\GpuPing.txt", EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0))) mLog->Delete(mLog);
    if (EFI_ERROR(Root->Open(Root, &mLog, L"\\GpuPing.txt", EFI_FILE_MODE_CREATE | EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0))) mLog = NULL;
  }
  Mode = HasArg(Li, L"dma") ? GP_DMA : HasArg(Li, L"repeat") ? GP_REPEAT : HasArg(Li, L"pramin") ? GP_PRAMIN : HasArg(Li, L"nv") ? GP_NV : HasArg(Li, L"pmu") ? GP_PMU : HasArg(Li, L"mc") ? GP_MC : HasArg(Li, L"soc") ? GP_SOC : HasArg(Li, L"survey") ? GP_SURVEY : HasArg(Li, L"mmio") ? GP_MMIO : HasArg(Li, L"ring") ? GP_RING : HasArg(Li, L"fecs") ? GP_FECS : HasArg(Li, L"dump") ? GP_DUMP : HasArg(Li, L"falcon") ? GP_FALCON : HasArg(Li, L"info") ? GP_INFO : HasArg(Li, L"go") ? GP_GO : GP_DRY;
  /* A second copy of the log per mode (\GpuPing-<mode>.txt), so that running another mode does not overwrite it. */
  if (Root) {
    static CHAR16 *const Name[] = { L"\\GpuPing-dry.txt", L"\\GpuPing-go.txt", L"\\GpuPing-info.txt", L"\\GpuPing-falcon.txt",
      L"\\GpuPing-dump.txt", L"\\GpuPing-fecs.txt", L"\\GpuPing-ring.txt", L"\\GpuPing-mmio.txt", L"\\GpuPing-survey.txt",
      L"\\GpuPing-soc.txt", L"\\GpuPing-mc.txt",
      L"\\GpuPing-pmu.txt", L"\\GpuPing-nv.txt", L"\\GpuPing-pramin.txt",
      L"\\GpuPing-repeat.txt", L"\\GpuPing-dma.txt" };
    if (!EFI_ERROR(Root->Open(Root, &mModeLog, Name[Mode], EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0))) mModeLog->Delete(mModeLog);
    if (EFI_ERROR(Root->Open(Root, &mModeLog, Name[Mode], EFI_FILE_MODE_CREATE | EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0))) mModeLog = NULL;
  }
  Emit(Mode == GP_DMA ? "GpuPing 0.9.18 (dma)\r\n" : Mode == GP_REPEAT ? "GpuPing 0.9.18 (repeat)\r\n" : Mode == GP_PRAMIN ? "GpuPing 0.9.18 (pramin)\r\n" : Mode == GP_NV ? "GpuPing 0.9.18 (nv)\r\n" : Mode == GP_PMU ? "GpuPing 0.9.18 (pmu)\r\n" : Mode == GP_MC ? "GpuPing 0.9.18 (mc)\r\n" : Mode == GP_SOC ? "GpuPing 0.9.18 (soc)\r\n" : Mode == GP_SURVEY ? "GpuPing 0.9.18 (survey)\r\n" : Mode == GP_MMIO ? "GpuPing 0.9.18 (mmio)\r\n" : Mode == GP_RING ? "GpuPing 0.9.18 (ring)\r\n" : Mode == GP_FECS ? "GpuPing 0.9.18 (fecs)\r\n" : Mode == GP_DUMP ? "GpuPing 0.9.18 (dump)\r\n" : Mode == GP_FALCON ? "GpuPing 0.9.18 (falcon)\r\n" : Mode == GP_INFO ? "GpuPing 0.9.18 (info)\r\n"
       : Mode == GP_GO ? "GpuPing 0.9.18 (go)\r\n" : "GpuPing 0.9.18 (dry run; add 'go', 'info', 'falcon', 'dump', 'fecs', 'ring', 'mmio', 'survey', 'soc', 'mc', 'pmu', 'nv', 'pramin', 'repeat' or 'dma')\r\n");
  /* survey: a 64 KiB aligned page with a known pattern for the PRAMIN window test (32 pages to find the alignment) */
  if ((Mode == GP_SURVEY || Mode == GP_MC) && !EFI_ERROR(gBS->AllocatePages(AllocateAnyPages, EfiBootServicesData, 32, &Pages))) {
    UINT32 I, *P = (UINT32 *)(UINTN)((Pages + 0xffff) & ~(EFI_PHYSICAL_ADDRESS)0xffff);
    for (I = 0; I < 0x10000 / 4; I++) P[I] = 0x57340000u | I;
    CleanInvalidate(P, 0x10000);
    Io.test_page = P;
    mTestPage = P;
    Io.test_page_addr = (UINTN)P;
  }
  if (Mode == GP_MC) {                  /* a second page below 4 GiB, to compare with the one above */
    LowPages = 0xffffffffu;
    if (!EFI_ERROR(gBS->AllocatePages(AllocateMaxAddress, EfiBootServicesData, 32, &LowPages))) {
      UINT32 I, *P = (UINT32 *)(UINTN)((LowPages + 0xffff) & ~(EFI_PHYSICAL_ADDRESS)0xffff);
      for (I = 0; I < 0x10000 / 4; I++) P[I] = 0x10574000u | I;
      CleanInvalidate(P, 0x10000);
      Io.low_page = P;
      Io.low_page_addr = (UINTN)P;
    } else LowPages = 0;
  }
  if (Mode == GP_PRAMIN || Mode == GP_DMA) {
    int N = 0;
    UINTN I;
    LogMemoryMap();
    for (I = 0; I < PRAMIN_PAGES; I++) {
      EFI_PHYSICAL_ADDRESS At = PraminAt[I];
      if (EFI_ERROR(gBS->AllocatePages(AllocateAddress, EfiBootServicesData, 16, &At))) {
        AsciiSPrint(Line, sizeof(Line), "pramin: not free, skipped : 0x%010lx\r\n", PraminAt[I]);
        Emit(Line);
        continue;
      }
      mPages[N].p = (volatile uint32_t *)(UINTN)At;
      mPages[N].addr = At;
      N++;
    }
    Io.pages = mPages;
    Io.npages = N;
    Io.sync = Sync;
  }
  { uint64_t F; __asm__ volatile ("mrs %0, cntfrq_el0" : "=r" (F)); Io.tick_hz = (uint32_t)F; }
  R = gp_run(&Io, Mode, &Boot0);
  if (Pages) gBS->FreePages(Pages, 32);
  if (LowPages) gBS->FreePages(LowPages, 32);
  for (Mode = 0; Mode < Io.npages; Mode++) gBS->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)mPages[Mode].p, 16);
  AsciiSPrint(Line, sizeof(Line), "RESULT: %a  BOOT_0=0x%08x\r\n", gp_result_name(R), Boot0);
  Emit(Line);
  if (mLog) mLog->Close(mLog);
  if (mModeLog) mModeLog->Close(mModeLog);
  if (Root) Root->Close(Root);
  return (R == GP_OK || R == GP_CHECKS_PASSED) ? EFI_SUCCESS : EFI_DEVICE_ERROR;
}
