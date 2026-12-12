/** @file
  WinxRemapDxe - boot Windows from \switchroot\winx\windows without moving any file (avoids 0xc000000f).

  Windows Boot Manager opens \EFI\Microsoft\Boot\BCD from the ROOT of the volume it was started from, and reads that
  volume with its own FAT parser through Block I/O. So a copy under \switchroot\winx\windows\EFI is never found.
  This driver makes the root directory entry "EFI" point at \switchroot\winx\windows\EFI *in the data returned by
  ReadBlocks only*. Nothing on the card is changed: writes to that directory sector get the original 32 bytes back.
  The hook is Boot Services code, so it is gone once Windows calls ExitBootServices.

  It turns on when an image located under \switchroot\winx\windows\ is loaded, and off when an image from another
  path (not \EFI\Microsoft\) is loaded. Also usable from the UEFI Shell: load WinxRemapDxe.efi
  FAT32 only. SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <Uefi.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/DevicePathLib.h>
#include <Protocol/BlockIo.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/DevicePath.h>

#define PREFIX      L"\\switchroot\\winx\\windows\\"
#define MAX_SECTOR  4096
#define ENTRY_SIZE  32

typedef struct {
  EFI_BLOCK_IO_PROTOCOL  *Part;       // volume holding the FAT32 file system
  UINT32  SecPerClus, FatStart, DataStart, RootClus, ClusCount, Bps;
} FAT32;

STATIC EFI_BLOCK_IO_PROTOCOL  *mDisk;            // hooked Block I/O (whole disk, or the volume if unpartitioned)
STATIC EFI_HANDLE             mVolume;
STATIC EFI_BLOCK_READ         mRead;
STATIC EFI_BLOCK_WRITE        mWrite;
STATIC EFI_LBA                mPatchLba;         // disk LBA of the overlaid root directory sector
STATIC UINTN                  mPatchOff;
STATIC UINT8                  mFake[ENTRY_SIZE], mReal[ENTRY_SIZE];
STATIC UINT8                  mSector[MAX_SECTOR];
STATIC VOID                   *mRegistration;

//
// ---- Block I/O hooks ----
//
STATIC
EFI_STATUS
EFIAPI
HookRead (EFI_BLOCK_IO_PROTOCOL *This, UINT32 MediaId, EFI_LBA Lba, UINTN Size, VOID *Buffer)
{
  EFI_STATUS  Status = mRead (This, MediaId, Lba, Size, Buffer);
  UINTN       Bps    = This->Media->BlockSize;

  if (!EFI_ERROR (Status) && (This == mDisk) && (Lba <= mPatchLba) && (mPatchLba < Lba + Size / Bps)) {
    CopyMem ((UINT8 *)Buffer + (UINTN)(mPatchLba - Lba) * Bps + mPatchOff, mFake, ENTRY_SIZE);
  }
  return Status;
}

STATIC
EFI_STATUS
EFIAPI
HookWrite (EFI_BLOCK_IO_PROTOCOL *This, UINT32 MediaId, EFI_LBA Lba, UINTN Size, VOID *Buffer)
{
  UINTN       Bps = This->Media->BlockSize;
  UINTN       Before;
  EFI_STATUS  Status;

  if ((This != mDisk) || (Size % Bps != 0) || (Lba > mPatchLba) || (mPatchLba >= Lba + Size / Bps)) {
    return mWrite (This, MediaId, Lba, Size, Buffer);
  }
  // Split around the overlaid sector so the fake entry never reaches the card. No allocation here.
  Before = (UINTN)(mPatchLba - Lba) * Bps;
  if (Before != 0) {
    Status = mWrite (This, MediaId, Lba, Before, Buffer);
    if (EFI_ERROR (Status)) return Status;
  }
  CopyMem (mSector, (UINT8 *)Buffer + Before, Bps);
  CopyMem (mSector + mPatchOff, mReal, ENTRY_SIZE);
  Status = mWrite (This, MediaId, mPatchLba, Bps, mSector);
  if (EFI_ERROR (Status)) return Status;
  if (Size > Before + Bps) {
    Status = mWrite (This, MediaId, mPatchLba + 1, Size - Before - Bps, (UINT8 *)Buffer + Before + Bps);
  }
  return Status;
}

//
// ---- minimal FAT32 reader ----
//
STATIC EFI_STATUS
ReadSector (FAT32 *F, UINT64 Sector, VOID *Buf)
{
  return F->Part->ReadBlocks (F->Part, F->Part->Media->MediaId, Sector, F->Bps, Buf);
}

STATIC EFI_STATUS
NextCluster (FAT32 *F, UINT32 Clus, UINT32 *Next)
{
  EFI_STATUS  Status = ReadSector (F, F->FatStart + (Clus * 4) / F->Bps, mSector);
  if (EFI_ERROR (Status)) return Status;
  *Next = ReadUnaligned32 ((UINT32 *)(mSector + (Clus * 4) % F->Bps)) & 0x0FFFFFFF;
  return EFI_SUCCESS;
}

STATIC UINT8
ShortSum (CONST UINT8 *N)
{
  UINT8 S = 0; UINTN I;
  for (I = 0; I < 11; I++) S = (UINT8)(((S & 1) << 7) + (S >> 1) + N[I]);
  return S;
}

STATIC BOOLEAN
SameName (CONST CHAR16 *A, CONST CHAR16 *B)
{
  for (; *A != 0 && *B != 0; A++, B++) {
    if (CharToUpper (*A) != CharToUpper (*B)) return FALSE;
  }
  return *A == *B;
}

typedef struct {
  UINT64  Sector;          // volume-relative sector of the entry
  UINTN   Offset;
  UINT8   Raw[ENTRY_SIZE];
  UINT32  Cluster;
} DIRENT_AT;

/**
  Look for directory Name in the directory starting at Clus. If Free != NULL it receives the first unused slot.
**/
STATIC EFI_STATUS
FindDir (FAT32 *F, UINT32 Clus, CONST CHAR16 *Name, DIRENT_AT *Out, DIRENT_AT *Free)
{
  STATIC CONST UINT8  Pos[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
  UINT8    *Dir;
  CHAR16   Long[261], Short[13];
  UINT8    Sum = 0;
  BOOLEAN  HaveLong = FALSE, HaveFree = FALSE;
  UINT32   Hops = 0, S;
  UINTN    Off, I, N;
  EFI_STATUS Status = EFI_NOT_FOUND;

  Dir = AllocatePool (F->Bps);
  if (Dir == NULL) return EFI_OUT_OF_RESOURCES;
  while (Clus >= 2 && Clus < F->ClusCount + 2 && Hops++ <= F->ClusCount) {
    for (S = 0; S < F->SecPerClus; S++) {
      UINT64 Sec = F->DataStart + (UINT64)(Clus - 2) * F->SecPerClus + S;
      Status = ReadSector (F, Sec, Dir);
      if (EFI_ERROR (Status)) goto Done;
      for (Off = 0; Off < F->Bps; Off += ENTRY_SIZE) {
        UINT8 *E = Dir + Off;
        if (E[0] == 0x00 || E[0] == 0xE5) {
          if (Free != NULL && !HaveFree) {
            Free->Sector = Sec; Free->Offset = Off; CopyMem (Free->Raw, E, ENTRY_SIZE); HaveFree = TRUE;
          }
          HaveLong = FALSE;
          if (E[0] == 0x00) { Status = EFI_NOT_FOUND; goto Done; }
          continue;
        }
        if ((E[11] & 0x3F) == 0x0F) {                                   // long name piece
          UINTN Ord = E[0] & 0x1F;
          if (Ord == 0 || Ord > 20) { HaveLong = FALSE; continue; }
          if (E[0] & 0x40) { ZeroMem (Long, sizeof (Long)); Sum = E[13]; HaveLong = TRUE; }
          if (HaveLong && Sum == E[13]) {
            for (I = 0; I < 13; I++) {
              CHAR16 C = (CHAR16)(E[Pos[I]] | (E[Pos[I] + 1] << 8));
              Long[(Ord - 1) * 13 + I] = (C == 0xFFFF) ? 0 : C;
            }
          }
          continue;
        }
        for (N = 0, I = 0; I < 8 && E[I] != ' '; I++) Short[N++] = E[I];
        if (E[8] != ' ') {
          Short[N++] = L'.';
          for (I = 8; I < 11 && E[I] != ' '; I++) Short[N++] = E[I];
        }
        Short[N] = 0;
        if ((E[11] & 0x18) == 0x10 &&
            (SameName (Short, Name) || (HaveLong && Sum == ShortSum (E) && SameName (Long, Name)))) {
          Out->Sector = Sec; Out->Offset = Off; CopyMem (Out->Raw, E, ENTRY_SIZE);
          Out->Cluster = ((UINT32)ReadUnaligned16 ((UINT16 *)(E + 20)) << 16) | ReadUnaligned16 ((UINT16 *)(E + 26));
          Status = EFI_SUCCESS;
          goto Done;
        }
        HaveLong = FALSE;
      }
    }
    Status = NextCluster (F, Clus, &Clus);
    if (EFI_ERROR (Status)) goto Done;
    Status = EFI_NOT_FOUND;
  }
Done:
  FreePool (Dir);
  if (Status == EFI_NOT_FOUND && Free != NULL && !HaveFree) Free->Sector = 0;
  return Status;
}

STATIC EFI_STATUS
MountFat32 (EFI_BLOCK_IO_PROTOCOL *Part, FAT32 *F)
{
  UINT8   *B = mSector;
  UINT32  Total, FatSz, Rsvd, Fats;

  F->Part = Part;
  F->Bps  = Part->Media->BlockSize;
  if (F->Bps < 512 || F->Bps > MAX_SECTOR) return EFI_UNSUPPORTED;
  if (EFI_ERROR (ReadSector (F, 0, B))) return EFI_DEVICE_ERROR;
  if (B[510] != 0x55 || B[511] != 0xAA || ReadUnaligned16 ((UINT16 *)(B + 11)) != F->Bps ||
      ReadUnaligned16 ((UINT16 *)(B + 17)) != 0 || ReadUnaligned16 ((UINT16 *)(B + 22)) != 0) {
    return EFI_UNSUPPORTED;                                             // not FAT32 (exFAT/NTFS/FAT16)
  }
  F->SecPerClus = B[13];
  Rsvd          = ReadUnaligned16 ((UINT16 *)(B + 14));
  Fats          = B[16];
  Total         = ReadUnaligned32 ((UINT32 *)(B + 32));
  FatSz         = ReadUnaligned32 ((UINT32 *)(B + 36));
  F->RootClus   = ReadUnaligned32 ((UINT32 *)(B + 44));
  if (F->SecPerClus == 0 || Fats == 0 || FatSz == 0 || Total <= Rsvd + Fats * FatSz) return EFI_VOLUME_CORRUPTED;
  F->FatStart  = Rsvd;
  F->DataStart = Rsvd + Fats * FatSz;
  F->ClusCount = (Total - F->DataStart) / F->SecPerClus;
  return EFI_SUCCESS;
}

//
// ---- install / remove ----
//
STATIC VOID
Disable (VOID)
{
  if (mDisk == NULL) return;
  if (mDisk->ReadBlocks == HookRead) mDisk->ReadBlocks = mRead;
  if (mDisk->WriteBlocks == HookWrite) mDisk->WriteBlocks = mWrite;
  mDisk = NULL;
  mVolume = NULL;
}

/** Disk handle below a partition handle, and the partition's first LBA. */
STATIC VOID
FindDisk (EFI_HANDLE Volume, EFI_BLOCK_IO_PROTOCOL **Disk, EFI_LBA *Start)
{
  EFI_DEVICE_PATH_PROTOCOL  *Path, *Copy, *Node, *Last = NULL, *Rest;
  EFI_HANDLE                Handle;
  EFI_BLOCK_IO_PROTOCOL     *Io;

  *Start = 0;
  if (EFI_ERROR (gBS->HandleProtocol (Volume, &gEfiDevicePathProtocolGuid, (VOID **)&Path))) return;
  Copy = DuplicateDevicePath (Path);
  if (Copy == NULL) return;
  for (Node = Copy; !IsDevicePathEnd (Node); Node = NextDevicePathNode (Node)) Last = Node;
  if (Last != NULL && DevicePathType (Last) == MEDIA_DEVICE_PATH && DevicePathSubType (Last) == MEDIA_HARDDRIVE_DP) {
    EFI_LBA First = ReadUnaligned64 (&((HARDDRIVE_DEVICE_PATH *)Last)->PartitionStart);
    SetDevicePathEndNode (Last);
    Rest = Copy;
    if (!EFI_ERROR (gBS->LocateDevicePath (&gEfiBlockIoProtocolGuid, &Rest, &Handle)) && IsDevicePathEnd (Rest) &&
        !EFI_ERROR (gBS->HandleProtocol (Handle, &gEfiBlockIoProtocolGuid, (VOID **)&Io))) {
      *Disk  = Io;
      *Start = First;
    }
  }
  FreePool (Copy);
}

STATIC EFI_STATUS
Enable (EFI_HANDLE Volume)
{
  STATIC CONST CHAR16  *CONST Dirs[] = { L"switchroot", L"winx", L"windows", L"EFI" };
  EFI_BLOCK_IO_PROTOCOL  *Part, *Disk;
  FAT32       F;
  DIRENT_AT   Hit, Root, Free;
  EFI_LBA     Start;
  UINT32      Clus;
  UINTN       I;
  EFI_STATUS  Status;

  if (mVolume == Volume) return EFI_SUCCESS;
  Disable ();
  Status = gBS->HandleProtocol (Volume, &gEfiBlockIoProtocolGuid, (VOID **)&Part);
  if (EFI_ERROR (Status)) return Status;
  Status = MountFat32 (Part, &F);
  if (EFI_ERROR (Status)) return Status;

  Clus = F.RootClus;
  for (I = 0; I < ARRAY_SIZE (Dirs); I++) {
    Status = FindDir (&F, Clus, Dirs[I], &Hit, NULL);
    if (EFI_ERROR (Status)) return Status;
    Clus = Hit.Cluster;
  }

  Free.Sector = 0;
  Status = FindDir (&F, F.RootClus, L"EFI", &Root, &Free);
  if (!EFI_ERROR (Status)) {                       // a root \EFI exists: redirect it
    CopyMem (mReal, Root.Raw, ENTRY_SIZE);
    CopyMem (mFake, Root.Raw, ENTRY_SIZE);
  } else if (Status == EFI_NOT_FOUND && Free.Sector != 0) {   // no root \EFI: show one in a free slot
    Root = Free;
    CopyMem (mReal, Free.Raw, ENTRY_SIZE);
    // The file system may add entries AFTER this slot while it shows the fake one. Writing an end-of-directory
    // byte (0x00) back would hide them, so a free slot is written back as "deleted" (0xE5) instead.
    mReal[0] = 0xE5;
    ZeroMem (mFake, ENTRY_SIZE);
    CopyMem (mFake, "EFI        ", 11);
    mFake[11] = 0x10;
  } else {
    return EFI_ERROR (Status) ? Status : EFI_VOLUME_FULL;
  }
  WriteUnaligned16 ((UINT16 *)(mFake + 20), (UINT16)(Clus >> 16));
  WriteUnaligned16 ((UINT16 *)(mFake + 26), (UINT16)Clus);

  Disk = Part;
  FindDisk (Volume, &Disk, &Start);
  if (Disk == Part) Start = 0;
  if (Disk->Media->BlockSize != F.Bps) return EFI_UNSUPPORTED;
  mPatchLba = Start + Root.Sector;
  mPatchOff = Root.Offset;
  mRead  = Disk->ReadBlocks;
  mWrite = Disk->WriteBlocks;
  mDisk  = Disk;
  mVolume = Volume;
  Disk->ReadBlocks  = HookRead;
  Disk->WriteBlocks = HookWrite;
  return EFI_SUCCESS;
}

//
// ---- image load notification ----
//
STATIC BOOLEAN
StartsWithNoCase (CONST CHAR16 *S, CONST CHAR16 *Prefix)
{
  for (; *Prefix != 0; S++, Prefix++) {
    if (CharToUpper (*S) != CharToUpper (*Prefix)) return FALSE;
  }
  return TRUE;
}

STATIC VOID
EFIAPI
OnImageLoaded (EFI_EVENT Event, VOID *Context)
{
  EFI_HANDLE                 Handle;
  EFI_LOADED_IMAGE_PROTOCOL  *Image;
  EFI_DEVICE_PATH_PROTOCOL   *Node;
  CHAR16                     Path[256];
  UINTN                      Size;

  for (;;) {
    Size = sizeof (Handle);
    if (EFI_ERROR (gBS->LocateHandle (ByRegisterNotify, NULL, mRegistration, &Size, &Handle))) return;
    if (EFI_ERROR (gBS->HandleProtocol (Handle, &gEfiLoadedImageProtocolGuid, (VOID **)&Image)) ||
        Image->DeviceHandle == NULL || Image->FilePath == NULL) {
      continue;
    }
    Path[0] = 0;
    for (Node = Image->FilePath; !IsDevicePathEnd (Node); Node = NextDevicePathNode (Node)) {
      if (DevicePathType (Node) == MEDIA_DEVICE_PATH && DevicePathSubType (Node) == MEDIA_FILEPATH_DP) {
        CONST CHAR16 *Part = ((FILEPATH_DEVICE_PATH *)Node)->PathName;
        if (Part[0] != L'\\' && (Path[0] == 0 || Path[StrLen (Path) - 1] != L'\\')) {
          if (EFI_ERROR (StrCatS (Path, ARRAY_SIZE (Path), L"\\"))) break;
        }
        if (EFI_ERROR (StrCatS (Path, ARRAY_SIZE (Path), Part))) break;
      }
    }
    if (Path[0] == 0) continue;                                   // firmware volume / memory images
    if (StartsWithNoCase (Path, PREFIX)) {
      EFI_STATUS Status = Enable (Image->DeviceHandle);
      Print (L"WinxRemap: \\EFI -> %sEFI: %r\r\n", PREFIX, Status);
    } else if (mDisk != NULL && !StartsWithNoCase (Path, L"\\EFI\\Microsoft\\")) {
      Disable ();
      Print (L"WinxRemap: off\r\n");
    }
  }
}

EFI_STATUS
EFIAPI
WinxRemapEntry (EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable)
{
  EFI_EVENT   Event;
  EFI_STATUS  Status = gBS->CreateEvent (EVT_NOTIFY_SIGNAL, TPL_CALLBACK, OnImageLoaded, NULL, &Event);

  if (EFI_ERROR (Status)) return Status;
  Status = gBS->RegisterProtocolNotify (&gEfiLoadedImageProtocolGuid, Event, &mRegistration);
  if (EFI_ERROR (Status)) gBS->CloseEvent (Event);
  return Status;          // resident: never unload while the notify/hooks point here
}
