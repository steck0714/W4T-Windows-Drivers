/* Test stand-in for bootmgfw.efi: started from \switchroot\winx\windows\EFI\BOOT, it asks a freshly mounted
   FatDxe (not WinxRemapDxe's own parser) for the fixed path Windows uses, \EFI\Microsoft\Boot\BCD. */
#include <Uefi.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>

EFI_STATUS EFIAPI RemapCheckEntry (EFI_HANDLE Image, EFI_SYSTEM_TABLE *St)
{
  EFI_LOADED_IMAGE_PROTOCOL *Li;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_FILE_PROTOCOL *Root, *F;
  CHAR8 Text[16] = {0};
  UINTN N = sizeof (Text) - 1;
  EFI_STATUS S;

  gBS->HandleProtocol (Image, &gEfiLoadedImageProtocolGuid, (VOID **)&Li);
  gBS->DisconnectController (Li->DeviceHandle, NULL, NULL);
  gBS->ConnectController (Li->DeviceHandle, NULL, NULL, TRUE);
  S = gBS->HandleProtocol (Li->DeviceHandle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs);
  if (EFI_ERROR (S) || EFI_ERROR (Fs->OpenVolume (Fs, &Root))) { Print (L"RESULT: FAIL no filesystem\n"); return S; }
  S = Root->Open (Root, &F, L"\\EFI\\Microsoft\\Boot\\BCD", EFI_FILE_MODE_READ, 0);
  if (EFI_ERROR (S)) { Print (L"RESULT: NOTFOUND \\EFI\\Microsoft\\Boot\\BCD %r\n", S); return S; }
  F->Read (F, &N, Text);
  F->Close (F);
  Print (L"RESULT: FOUND BCD content=%a\n", Text);
  /* force a write that rewrites the root directory sector while the overlay is active */
  S = Root->Open (Root, &F, L"\\created.txt", EFI_FILE_MODE_CREATE | EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0);
  if (!EFI_ERROR (S)) { N = 5; F->Write (F, &N, "hello"); F->Close (F); }
  Print (L"RESULT: write %r\n", S);
  Root->Close (Root);
  return EFI_SUCCESS;
}
