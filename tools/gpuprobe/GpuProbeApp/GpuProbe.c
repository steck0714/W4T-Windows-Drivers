/* Read-only probe. Every access is a register read; nothing is written except the log file. */
#include <Uefi.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/IoLib.h>
#include <Library/PrintLib.h>
#include <Library/I2cLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>
#include <Guid/FileInfo.h>

#define APB_MISC_GP_HIDREV 0x70000804
#define PMC_BASE           0x7000E400
#define PMC_PWRGATE_STATUS 0x38      /* bit n = partition n powered */
#define CAR_BASE           0x60006000
#define PG_NVDEC 25
#define PG_NVJPG 26
#define PG_3D    1                   /* GPU (TEGRA_POWERGATE_3D) */
#define MAX77621_CPU_ADDR 0x1B
#define MAX77621_GPU_ADDR 0x1C   /* hekate bdk/power/max7762x.h; 1.0 read 0x1B (the CPU rail) by mistake */
#define PMC_GPU_RG_CNTRL   0x2D4
#define FUSE_CPU_SPEEDO_2  0x7000F930
#define MAX77620_ADDR 0x3C
#define I2C5 4

static CHAR8 *Log; static UINTN LogLen, LogCap;

static VOID Out(CONST CHAR16 *Fmt, ...)
{
  CHAR16 Line[200]; VA_LIST A; CHAR8 Utf8[220]; UINTN I, N;
  VA_START(A, Fmt); UnicodeVSPrint(Line, sizeof(Line), Fmt, A); VA_END(A);
  Print(L"%s", Line);
  for (I = 0, N = 0; Line[I] && N < sizeof(Utf8) - 2; ++I) { if (Line[I] == L'\n') Utf8[N++] = '\r'; Utf8[N++] = (CHAR8)Line[I]; }
  if (LogLen + N < LogCap) { CopyMem(Log + LogLen, Utf8, N); LogLen += N; }
}

static UINT32 Car(UINT32 Off) { return MmioRead32(CAR_BASE + Off); }

static VOID DumpPmic(UINT32 Addr, UINT32 First, UINT32 Count, CONST CHAR16 *Name)
{
  UINT32 R; UINT8 Reg, V;
  Out(L"%s (I2C5 0x%02x):", Name, Addr);
  for (R = 0; R < Count; ++R) {
    Reg = (UINT8)(First + R);
    if (i2c_xfer_packet(I2C5, Addr, &Reg, 1, &V, 1) == 0) { Out(L" [%02x]=--", Reg); }
    else Out(L" [%02x]=%02x", Reg, V);
  }
  Out(L"\n");
}

/* The preconditions tg_gpu_power_up() (W4T TegraGpu, Erista) checks before it touches anything.
   No GPU register (0x57000000) is read: with the GPU in reset that access would hang the CPU. */
static VOID GpuSection(UINT32 Hid)
{
  UINT32 Clamp = MmioRead32(PMC_BASE + PMC_GPU_RG_CNTRL), Rst = Car(0x28C), Clk = Car(0x280);
  Out(L"PMC GPU_RG_CNTRL=0x%08x  clamp=%d\n", Clamp, Clamp & 1);
  Out(L"GPU (X bit24) clk=%d reset=%d, GPU ref clk (X bit29)=%d\n", (Clk >> 24) & 1, (Rst >> 24) & 1, (Clk >> 29) & 1);
  Out(L"CAR PLLP_OUT5(0x67C)=0x%08x  MC flush ctrl/status=0x%08x/0x%08x\n", Car(0x67C), MmioRead32(0x70019970), MmioRead32(0x70019974));
  if (Car(0x14) & (1u << 7))        /* CLK_OUT_ENB_H bit7 = FUSE clock */
    Out(L"FUSE CPU_SPEEDO_2 (GPU speedo)=%d\n", MmioRead32(FUSE_CPU_SPEEDO_2));
  else
    Out(L"FUSE clock off: speedo not read\n");
  Out(L"tg_gpu_power_up preconditions: T210=%d reset=%d clamp=%d -> %s\n",
      (Hid & 0xFFF0) == 0x2110, (Rst >> 24) & 1, Clamp & 1,
      ((Hid & 0xFFF0) == 0x2110 && ((Rst >> 24) & 1) && (Clamp & 1)) ? L"MET" : L"NOT MET");
}

EFI_STATUS EFIAPI GpuProbeMain(EFI_HANDLE Image, EFI_SYSTEM_TABLE *St)
{
  UINT32 Hid, Pg, Y, X, W; UINT8 Reg = 4, Id = 0; BOOLEAN Erista;
  EFI_LOADED_IMAGE_PROTOCOL *Li = NULL; EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs = NULL;
  EFI_FILE_PROTOCOL *Root = NULL, *F = NULL;
  LogCap = 16384; Log = AllocateZeroPool(LogCap);
  if (!Log) return EFI_OUT_OF_RESOURCES;
  i2c_init(I2C5);
  Hid = MmioRead32(APB_MISC_GP_HIDREV);
  Out(L"GpuProbe 1.1 (read-only)\n");
  Out(L"HIDREV=0x%08x chipid=0x%02x major=%d minor=%d\n", Hid, (Hid >> 8) & 0xFF, (Hid >> 4) & 0xF, (Hid >> 16) & 0xF);
  /* MAX77621 at 0x1C is the Erista GPU rail; no answer is itself a result */
  Erista = (i2c_xfer_packet(I2C5, MAX77621_GPU_ADDR, &Reg, 1, &Id, 1) != 0);
  Out(L"MAX77621 GPU rail (0x1C) %s, CHIPID1=0x%02x\n", Erista ? L"present" : L"absent", Id);
  Pg = MmioRead32(PMC_BASE + PMC_PWRGATE_STATUS);
  Out(L"PMC PWRGATE_STATUS=0x%08x  3D=%d NVDEC=%d NVJPG=%d\n", Pg, (Pg >> PG_3D) & 1, (Pg >> PG_NVDEC) & 1, (Pg >> PG_NVJPG) & 1);
  X = Car(0x280); Y = Car(0x298); W = Car(0x364);
  Out(L"CAR CLK_OUT_ENB X=0x%08x Y=0x%08x W=0x%08x  (NVDEC=Y[2] NVJPG=Y[3])\n", X, Y, W);
  Out(L"CAR RST_DEVICES X=0x%08x Y=0x%08x  (1 = held in reset)\n", Car(0x28C), Car(0x2A4));
  Out(L"CAR NVDEC src(0x698)=0x%08x NVJPG src(0x69C)=0x%08x HOST1X src(0x180)=0x%08x PLLP_BASE(0xA0)=0x%08x\n", Car(0x698), Car(0x69C), Car(0x180), Car(0xA0));
  Out(L"CAR SLCG/MBIST(0x554)=0x%08x\n", Car(0x554));
  DumpPmic(MAX77621_GPU_ADDR, 0, 6, L"MAX77621 GPU VOUT/DVS/CTRL1/CTRL2/ID1/ID2");
  DumpPmic(MAX77621_CPU_ADDR, 0, 6, L"MAX77621 CPU VOUT/DVS/CTRL1/CTRL2/ID1/ID2 (reference only)");
  DumpPmic(MAX77620_ADDR, 0x3C, 1, L"MAX77620 GPIO6 (GPU rail EN)");
  DumpPmic(MAX77620_ADDR, 0x40, 1, L"MAX77620 AME_GPIO");
  GpuSection(Hid);
  DumpPmic(MAX77620_ADDR, 0x16, 4, L"MAX77620 SD0 (vdd_core) regs 16-19");
  Out(L"Result: NVDEC/NVJPG powered=%d/%d clk=%d/%d -> %s\n", (Pg >> PG_NVDEC) & 1, (Pg >> PG_NVJPG) & 1, (Y >> 2) & 1, (Y >> 3) & 1,
      (((Pg >> PG_NVDEC) & 1) || ((Pg >> PG_NVJPG) & 1)) ? L"already powered at boot (driver inherits state)" : L"power-gated at boot (cold power-up path would be needed)");

  if (!EFI_ERROR(gBS->HandleProtocol(Image, &gEfiLoadedImageProtocolGuid, (VOID **)&Li)) && Li->DeviceHandle &&
      !EFI_ERROR(gBS->HandleProtocol(Li->DeviceHandle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs)) &&
      !EFI_ERROR(Fs->OpenVolume(Fs, &Root)) &&
      !EFI_ERROR(Root->Open(Root, &F, L"\\GpuProbe.txt", EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0))) {
    UINTN N = LogLen; F->SetPosition(F, 0); F->Write(F, &N, Log); F->Flush(F); F->Close(F); Root->Close(Root);
    Print(L"saved \\GpuProbe.txt (%d bytes)\n", (UINT32)LogLen);
  } else Print(L"could not write \\GpuProbe.txt\n");
  Print(L"press any key to exit\n");
  { UINTN Idx; gBS->WaitForEvent(1, &St->ConIn->WaitForKey, &Idx); }
  FreePool(Log);
  return EFI_SUCCESS;
}
