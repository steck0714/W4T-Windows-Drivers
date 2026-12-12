/* XusbProbe: data needed for XhciDxeTegra. Read-only probe. Every access is a register read; nothing is written except the log file. */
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

#define PMC_BASE   0x7000E400
#define CAR_BASE   0x60006000
#define FUSE_BASE  0x7000F800
#define PADCTL     0x7009F000
#define XUSB_HCD   0x70090000
#define XUSB_FPCI  0x70098000
#define XUSB_IPFS  0x70099000
#define I2C1 0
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

static UINT32 Rd(UINTN A) { return MmioRead32(A); }
static UINT32 Car(UINT32 Off) { return MmioRead32(CAR_BASE + Off); }

static VOID Regs(CONST CHAR16 *Name, UINTN Base, CONST UINT16 *Off, UINTN N)
{
  UINTN I;
  Out(L"%s:", Name);
  for (I = 0; I < N; ++I) Out(L" [%03x]=%08x", Off[I], Rd(Base + Off[I]));
  Out(L"\n");
}

static VOID I2cRegs(UINT32 Bus, UINT32 Addr, CONST UINT8 *Reg, UINTN N, UINT32 Len, CONST CHAR16 *Name)
{
  UINTN I; UINT32 B; UINT8 R, V[4];
  Out(L"%s (0x%02x):", Name, Addr);
  for (I = 0; I < N; ++I) {
    R = Reg[I]; SetMem(V, sizeof(V), 0);
    if (i2c_xfer_packet(Bus, Addr, &R, 1, V, Len) == 0) { Out(L" [%02x]=--", R); continue; }
    Out(L" [%02x]=", R);
    for (B = 0; B < Len; ++B) Out(L"%02x", V[B]);
  }
  Out(L"\n");
}

/* \tegra21x_xusb_firmware on any FAT volume: size and header fields only (NVIDIA's file, not copied). */
static VOID Firmware(VOID)
{
  EFI_HANDLE *H = NULL; UINTN Count = 0, I; BOOLEAN Found = FALSE;
  if (EFI_ERROR(gBS->LocateHandleBuffer(ByProtocol, &gEfiSimpleFileSystemProtocolGuid, NULL, &Count, &H))) return;
  for (I = 0; I < Count; ++I) {
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs; EFI_FILE_PROTOCOL *Root, *F; UINT8 Hdr[256]; UINTN N = sizeof(Hdr); UINT64 Size = 0;
    if (EFI_ERROR(gBS->HandleProtocol(H[I], &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs)) || EFI_ERROR(Fs->OpenVolume(Fs, &Root))) continue;
    if (!EFI_ERROR(Root->Open(Root, &F, L"\\tegra21x_xusb_firmware", EFI_FILE_MODE_READ, 0))) {
      F->SetPosition(F, MAX_UINT64); F->GetPosition(F, &Size); F->SetPosition(F, 0);
      if (!EFI_ERROR(F->Read(F, &N, Hdr)) && N == sizeof(Hdr)) {
        /* offsets follow XUSB_FW_HEADER in XusbInit.c */
        Out(L"XUSB firmware on volume %d: size=%ld BootCodeTag=%08x BootCodeSize=%08x Cksum=%08x VersionId=%08x FwImgLen=%08x\n",
            (UINT32)I, Size, *(UINT32 *)(Hdr + 8), *(UINT32 *)(Hdr + 12), *(UINT32 *)(Hdr + 40), *(UINT32 *)(Hdr + 72), *(UINT32 *)(Hdr + 100));
        Found = TRUE;
      }
      F->Close(F);
    }
    Root->Close(Root);
  }
  if (!Found) Out(L"XUSB firmware \\tegra21x_xusb_firmware: not found on any volume\n");
  FreePool(H);
}

EFI_STATUS EFIAPI XusbProbeMain(EFI_HANDLE Image, EFI_SYSTEM_TABLE *St)
{
  static CONST UINT16 CarOff[] = { 0x004, 0x008, 0x00C, 0x010, 0x014, 0x018, 0x358, 0x35C, 0x360, 0x364, 0x298, 0x2A4, 0x0A0, 0x0C0, 0x0C4, 0x0E8,
                                   0x48C, 0x480, 0x488, 0x4C0, 0x600, 0x604, 0x608, 0x610, 0x6CC };
  static CONST UINT16 PadOff[] = { 0x004, 0x008, 0x014, 0x020, 0x024, 0x080, 0x084, 0x088, 0x08C, 0x284, 0x288, 0xC60 };
  static CONST UINT8 Ldo[] = { 0x23, 0x25, 0x27, 0x29, 0x2B, 0x2D, 0x2F, 0x31, 0x33 };
  static CONST UINT8 Gpio[] = { 0x36, 0x37, 0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x40 };
  static CONST UINT8 Bm[] = { 0x02, 0x03 };
  static CONST UINT8 Bq[] = { 0x00, 0x01, 0x08, 0x0A };
  UINT32 Pg, RstU, EnbU, RstW, EnbW, Len; BOOLEAN Pad, Host;
  EFI_LOADED_IMAGE_PROTOCOL *Li = NULL; EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs = NULL;
  EFI_FILE_PROTOCOL *Root = NULL, *F = NULL;

  LogCap = 16384; Log = AllocateZeroPool(LogCap);
  if (!Log) return EFI_OUT_OF_RESOURCES;
  Out(L"XusbProbe 1.0 (read-only)\n");
  Out(L"HIDREV=0x%08x\n", Rd(0x70000804));
  Pg = Rd(PMC_BASE + 0x38);
  Out(L"PMC PWRGATE_STATUS=0x%08x XUSBA=%d XUSBB=%d XUSBC=%d  USB_AO=0x%08x\n", Pg, (Pg >> 20) & 1, (Pg >> 21) & 1, (Pg >> 22) & 1, Rd(PMC_BASE + 0xF0));
  Regs(L"CAR", CAR_BASE, CarOff, ARRAY_SIZE(CarOff));
  RstU = Car(0x00C); EnbU = Car(0x018); RstW = Car(0x35C); EnbW = Car(0x364);
  /* Same guards as XusbInitApp: an XUSB register read with its clock off or in reset hangs the CPU. */
  Pad = ((Pg >> 20) & 1) && (EnbW & BIT15) && !(RstW & (BIT14 | BIT15));
  Host = Pad && ((Pg >> 22) & 1) && (EnbU & BIT25) && !(RstU & BIT25) && (EnbW & BIT28) && !(RstW & BIT28);
  if (Car(0x14) & (1u << 7)) Out(L"FUSE USB_CALIB=0x%08x EXT=0x%08x\n", Rd(FUSE_BASE + 0x1F0), Rd(FUSE_BASE + 0x350));
  else Out(L"FUSE clock off: USB calibration not read\n");
  if (Pad) Regs(L"PADCTL", PADCTL, PadOff, ARRAY_SIZE(PadOff));
  else Out(L"XUSB pad clock/reset off -> PADCTL not read\n");
  if (Host) {
    Len = Rd(XUSB_HCD) & 0xFF;
    Out(L"IPFS cfg=%08x FPCI cfg1=%08x cfg4=%08x\n", Rd(XUSB_IPFS + 0x180), Rd(XUSB_FPCI + 0x4), Rd(XUSB_FPCI + 0x10));
    Out(L"xHCI CAPLENGTH=%02x HCIVERSION=%04x HCSPARAMS1=%08x USBCMD=%08x USBSTS=%08x\n", Len, Rd(XUSB_HCD) >> 16, Rd(XUSB_HCD + 4), Rd(XUSB_HCD + Len), Rd(XUSB_HCD + Len + 4));
  } else Out(L"XUSB host clock/reset off -> FPCI/xHCI not read\n");

  if (Car(0x14) & (1u << 15)) {     /* CLK_OUT_ENB_H bit15 = I2C5 */
    i2c_init(I2C5);
    I2cRegs(I2C5, 0x3C, Ldo, ARRAY_SIZE(Ldo), 1, L"MAX77620 LDO0-8 CNFG1");
    I2cRegs(I2C5, 0x3C, Gpio, ARRAY_SIZE(Gpio), 1, L"MAX77620 GPIO0-7/AME");
  } else Out(L"I2C5 clock off: PMIC not read\n");
  if (Car(0x10) & (1u << 12)) {     /* CLK_OUT_ENB_L bit12 = I2C1 */
    i2c_init(I2C1);
    I2cRegs(I2C1, 0x18, Bm, ARRAY_SIZE(Bm), 2, L"BM92T USB-PD STATUS1/2");
    I2cRegs(I2C1, 0x6B, Bq, ARRAY_SIZE(Bq), 1, L"BQ24193 charger REG00/01/08/0A");
  } else Out(L"I2C1 clock off: BM92T/BQ not read\n");
  Firmware();

  if (!EFI_ERROR(gBS->HandleProtocol(Image, &gEfiLoadedImageProtocolGuid, (VOID **)&Li)) && Li->DeviceHandle &&
      !EFI_ERROR(gBS->HandleProtocol(Li->DeviceHandle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs)) &&
      !EFI_ERROR(Fs->OpenVolume(Fs, &Root)) &&
      !EFI_ERROR(Root->Open(Root, &F, L"\\XusbProbe.txt", EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0))) {
    UINTN N = LogLen; F->SetPosition(F, 0); F->Write(F, &N, Log); F->Flush(F); F->Close(F); Root->Close(Root);
    Print(L"saved \\XusbProbe.txt (%d bytes)\n", (UINT32)LogLen);
  } else Print(L"could not write \\XusbProbe.txt\n");
  Print(L"press any key to exit\n");
  { UINTN Idx; gBS->WaitForEvent(1, &St->ConIn->WaitForKey, &Idx); }
  FreePool(Log);
  return EFI_SUCCESS;
}
