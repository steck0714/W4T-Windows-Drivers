/* SPDX-License-Identifier: GPL-2.0-only
 * UEFI front end of sc7check.c.  Shell:  Sc7Check.efi     Log: \Sc7Check.txt on the volume it was started from. */
#include <Uefi.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/IoLib.h>
#include <Library/PrintLib.h>
#include <Library/BaseLib.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>
#include "sc7check.h"

static EFI_FILE_PROTOCOL *mLog;

static void Emit(CONST CHAR8 *Line)
{
  UINTN N = AsciiStrLen(Line);
  Print(L"%a", Line);
  if (mLog) { mLog->Write(mLog, &N, (VOID *)Line); mLog->Flush(mLog); }
}

static void Log(void *C, const char *Msg, uint64_t V)
{
  CHAR8 Line[200];
  AsciiSPrint(Line, sizeof(Line), "%a : 0x%lx\r\n", Msg, V);
  Emit(Line);
}

static uint32_t Rd32(void *C, uint32_t A) { return MmioRead32(A); }

static int64_t Smc(void *C, uint32_t Fid, uint64_t A1, uint64_t A2)
{
  register uint64_t x0 __asm__("x0") = Fid;
  register uint64_t x1 __asm__("x1") = A1;
  register uint64_t x2 __asm__("x2") = A2;
  register uint64_t x3 __asm__("x3") = 0;
  __asm__ volatile ("smc #0" : "+r" (x0), "+r" (x1), "+r" (x2), "+r" (x3) ::
                    "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
  /* 32-bit calls return a signed 32-bit value in w0 */
  return (Fid & 0x40000000u) ? (int64_t)x0 : (int64_t)(int32_t)x0;
}

EFI_STATUS EFIAPI Sc7CheckMain(EFI_HANDLE Image, EFI_SYSTEM_TABLE *St)
{
  EFI_LOADED_IMAGE_PROTOCOL *Li;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_FILE_PROTOCOL *Root = NULL;
  sc7_io Io = { Rd32, Smc, Log, NULL };
  sc7_result R;
  CHAR8 Line[200];
  EFI_STATUS S = gBS->HandleProtocol(Image, &gEfiLoadedImageProtocolGuid, (VOID **)&Li);

  if (EFI_ERROR(S)) return S;
  if (!EFI_ERROR(gBS->HandleProtocol(Li->DeviceHandle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs)) &&
      !EFI_ERROR(Fs->OpenVolume(Fs, &Root))) {
    if (!EFI_ERROR(Root->Open(Root, &mLog, L"\\Sc7Check.txt", EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0))) mLog->Delete(mLog);
    if (EFI_ERROR(Root->Open(Root, &mLog, L"\\Sc7Check.txt", EFI_FILE_MODE_CREATE | EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0))) mLog = NULL;
  }
  Emit("Sc7Check 0.1 (read only)\r\n");
  R = sc7_check(&Io);
  AsciiSPrint(Line, sizeof(Line), "RESULT: %a\r\n", sc7_result_name(R));
  Emit(Line);
  if (mLog) mLog->Close(mLog);
  if (Root) Root->Close(Root);
  return R == SC7_READY ? EFI_SUCCESS : EFI_UNSUPPORTED;
}
