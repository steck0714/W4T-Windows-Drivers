/** @file
  StorageXfer - browse the volumes UEFI can see, pick files/folders and copy them, or look at them.

  Sources: the SD card, USB sticks, HDD/SSD in USB enclosures, ... as long as a SimpleFileSystem exists for them.
  The EfiFs drivers in the firmware provide NTFS/exFAT (Windows), ext2/3/4, XFS, Btrfs (Linux) and F2FS, ext4, EROFS
  (Android) read access; the stock FAT driver provides FAT12/16/32 with write access.
  Writes therefore only go to FAT volumes (the EfiFs drivers are read-only). Files above 4 GiB are split into
  NAME.001, NAME.002, ... (optional) because FAT cannot hold them.

  Input: Switch volume/power buttons (SidebandButtonDxe delivers them as Up/Down/Enter), a USB keyboard, the touch
  screen (AbsolutePointer). Everything is reachable with Up/Down/Enter alone: Enter on a file opens an action menu,
  the first list entry ".." goes up, and the Menu button/entry offers the rest.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Protocol/AbsolutePointer.h>
#include <Protocol/BlockIo.h>
#include <Protocol/DevicePath.h>
#include <Protocol/SimpleFileSystem.h>
#include <Guid/FileInfo.h>
#include <Guid/FileSystemInfo.h>

#define APP_VERSION      L"1.0"
#define MAX_COLS         240
#define MAX_PTRS         8
#define MAX_PATH_CHARS   600
#define COPY_BUF_BYTES   (1024 * 1024)
#define FAT_FILE_MAX     0xFFFFFFFFULL
#define SPLIT_PART_BYTES 0xFFFF0000ULL
#define MAX_ERR          40
#define ERR_LEN          150

#define ATTR_NORMAL   EFI_TEXT_ATTR (EFI_LIGHTGRAY, EFI_BLACK)
#define ATTR_TITLE    EFI_TEXT_ATTR (EFI_WHITE, EFI_BLUE)
#define ATTR_HEADER   EFI_TEXT_ATTR (EFI_BLACK, EFI_CYAN)
#define ATTR_CURSOR   EFI_TEXT_ATTR (EFI_BLACK, EFI_LIGHTGRAY)
#define ATTR_DIR      EFI_TEXT_ATTR (EFI_LIGHTCYAN, EFI_BLACK)
#define ATTR_MARK     EFI_TEXT_ATTR (EFI_YELLOW, EFI_BLACK)
#define ATTR_ERROR    EFI_TEXT_ATTR (EFI_LIGHTRED, EFI_BLACK)
#define ATTR_GOOD     EFI_TEXT_ATTR (EFI_LIGHTGREEN, EFI_BLACK)
#define ATTR_BUTTON   EFI_TEXT_ATTR (EFI_BLACK, EFI_GREEN)
#define ATTR_POPUP    EFI_TEXT_ATTR (EFI_WHITE, EFI_BLUE)
#define ATTR_POPSEL   EFI_TEXT_ATTR (EFI_BLACK, EFI_LIGHTGRAY)

//
// ---------------------------------------------------------------------------------------------------------------
// types
// ---------------------------------------------------------------------------------------------------------------
//
typedef enum {
  FsUnknown = 0, FsFat12, FsFat16, FsFat32, FsNtfs, FsExFat, FsExt2, FsExt3, FsExt4, FsXfs, FsBtrfs, FsF2fs,
  FsErofs, FsIso9660, FsHfsPlus, FsFirmware, FsKindMax
} FS_KIND;

STATIC CONST CHAR16 *mFsName[FsKindMax] = {
  L"?", L"FAT12", L"FAT16", L"FAT32", L"NTFS", L"exFAT", L"ext2", L"ext3", L"ext4", L"XFS", L"Btrfs", L"F2FS",
  L"EROFS", L"ISO9660", L"HFS+", L"FV"
};

typedef struct {
  EFI_HANDLE                       Handle;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *Fs;
  CHAR16                           Label[40];
  CHAR16                           Bus[12];
  FS_KIND                          Kind;
  UINT64                           Size;
  UINT64                           Free;
  UINT32                           BlockSize;
  BOOLEAN                          HaveInfo;
  BOOLEAN                          ReadOnly;
} VOLUME;

typedef struct {
  CHAR16     *Name;
  UINT64     Size;
  BOOLEAN    IsDir;
  BOOLEAN    Marked;
  UINT64     Attribute;
  EFI_TIME   Mod;
} DIRENT;

typedef struct {
  EFI_HANDLE  Volume;
  CHAR16      *Parent;
  CHAR16      *Name;
  BOOLEAN     IsDir;
  UINT64      Size;
} CLIP_ITEM;

typedef enum {
  XInNone = 0, XInKey, XInTouch
} XIN_KIND;

typedef struct {
  XIN_KIND  Kind;
  UINT16    Scan;
  CHAR16    Ch;
  UINTN     Col;
  UINTN     Row;
} XINPUT;

typedef enum {
  CmdNone = 0, CmdUp, CmdDown, CmdPageUp, CmdPageDown, CmdHome, CmdEnd, CmdEnter, CmdBack, CmdMark, CmdMarkAll,
  CmdClearMarks, CmdCopy, CmdPaste, CmdView, CmdInfo, CmdVolumes, CmdMenu, CmdRescan, CmdMkdir, CmdRun, CmdQuit,
  CmdToggleMode, CmdHelp
} CMD;

typedef struct {
  UINTN  C0;
  UINTN  C1;
  CMD    Cmd;
} BUTTON;

typedef enum {
  ConflictAsk = 0, ConflictOverwriteAll, ConflictSkipAll
} CONFLICT;

typedef struct {
  BOOLEAN   Verify;
  BOOLEAN   Split;
  BOOLEAN   Cancel;
  BOOLEAN   DstFat;
  CONFLICT  Policy;
  UINT8     *Buf;
  UINTN     BufSize;
  UINT64    TotalWork;
  UINT64    DoneWork;
  UINT64    TotalBytes;
  UINT64    CopiedBytes;
  UINTN     TotalFiles;
  UINTN     DoneFiles;
  UINTN     Skipped;
  UINTN     Failed;
  UINTN     SplitFiles;
  UINTN     LastDrawTick;
  UINTN     ErrCount;
  UINT64    CurSize;
  UINT64    CurDone;
  BOOLEAN   SameDir;                   // the item being copied is pasted into the folder it came from
  BOOLEAN   SrcSameVol;                // the item being copied lives on the destination volume (a "replace" could hit the source itself)
  BOOLEAN   Verifying;
  CHAR16    Cur[MAX_PATH_CHARS];
  CHAR16    Err[MAX_ERR][ERR_LEN];
} XFER;

//
// ---------------------------------------------------------------------------------------------------------------
// globals
// ---------------------------------------------------------------------------------------------------------------
//
STATIC UINTN                          mCols = 80;
STATIC UINTN                          mRows = 25;
STATIC EFI_ABSOLUTE_POINTER_PROTOCOL  *mPtrs[MAX_PTRS];
STATIC UINTN                          mPtrCount;
STATIC BOOLEAN                        mTouchLatch;
STATIC volatile UINTN                 mTicks;
STATIC EFI_EVENT                      mTickEvent;
STATIC UINT32                         mCrcTable[256];

STATIC VOLUME      *mVols;
STATIC UINTN       mVolCount;

STATIC DIRENT      *mEnt;
STATIC UINTN       mEntCount;
STATIC UINTN       mEntCap;

STATIC CLIP_ITEM   *mClip;
STATIC UINTN       mClipCount;
STATIC UINT64      mClipBytes;

STATIC BOOLEAN     mVerify = TRUE;
STATIC BOOLEAN     mSplit  = TRUE;

STATIC BUTTON      mButtons[12];
STATIC UINTN       mButtonCount;

STATIC XFER        mX;
STATIC UINTN       mDepth;                 // folder nesting while copying/scanning (guards loops and the stack)

#define MAX_DEPTH  40

//
// ---------------------------------------------------------------------------------------------------------------
// small helpers
// ---------------------------------------------------------------------------------------------------------------
//
STATIC
VOID
CrcInit (
  VOID
  )
{
  UINT32  N;
  UINT32  K;
  UINT32  C;

  for (N = 0; N < 256; N++) {
    C = N;
    for (K = 0; K < 8; K++) {
      C = (C & 1) ? (0xEDB88320U ^ (C >> 1)) : (C >> 1);
    }
    mCrcTable[N] = C;
  }
}

STATIC
UINT32
CrcUpdate (
  UINT32       Crc,
  CONST UINT8  *P,
  UINTN        N
  )
{
  Crc = ~Crc;
  while (N-- != 0) {
    Crc = mCrcTable[(Crc ^ *P++) & 0xFF] ^ (Crc >> 8);
  }
  return ~Crc;
}

STATIC
VOID
FmtSize (
  UINT64  Value,
  CHAR16  *Out,
  UINTN   OutChars
  )
{
  STATIC CONST CHAR16  *Unit[] = { L"B", L"KiB", L"MiB", L"GiB", L"TiB", L"PiB" };
  UINTN                U = 0;
  UINT64               Whole = Value;
  UINT64               Rem = 0;

  while (Whole >= 1024 && U < 5) {
    Rem = Whole & 1023;
    Whole >>= 10;
    U++;
  }
  if (U == 0) {
    UnicodeSPrint (Out, OutChars * sizeof (CHAR16), L"%llu B", Whole);
  } else {
    UnicodeSPrint (Out, OutChars * sizeof (CHAR16), L"%llu.%llu %s", Whole, (Rem * 10) / 1024, Unit[U]);
  }
}

STATIC
CHAR16
Fold (
  CHAR16  C
  )
{
  return (C >= L'a' && C <= L'z') ? (CHAR16)(C - L'a' + L'A') : C;
}

STATIC
INTN
StriCmp (
  CONST CHAR16  *A,
  CONST CHAR16  *B
  )
{
  while (*A != 0 && Fold (*A) == Fold (*B)) {
    A++;
    B++;
  }
  return (INTN)Fold (*A) - (INTN)Fold (*B);
}

//
// Same folder? Case-insensitive, '/' equals '\\', repeated and trailing separators ignored, so "\\A\\B", "\\a\\b\\" and
// "/A//B" are one folder. A plain string compare missed these, and pasting a file over itself deletes the source.
//
STATIC
BOOLEAN
PathSame (
  CONST CHAR16  *A,
  CONST CHAR16  *B
  )
{
  for ( ; ;) {
    while (*A == L'\\' || *A == L'/') {
      A++;
    }
    while (*B == L'\\' || *B == L'/') {
      B++;
    }
    if ((*A == 0) || (*B == 0)) {
      return (BOOLEAN)(*A == 0 && *B == 0);
    }
    while (*A != 0 && *A != L'\\' && *A != L'/' && *B != 0 && *B != L'\\' && *B != L'/') {
      if (Fold (*A) != Fold (*B)) {
        return FALSE;
      }
      A++;
      B++;
    }
    if (!((*A == 0 || *A == L'\\' || *A == L'/') && (*B == 0 || *B == L'\\' || *B == L'/'))) {
      return FALSE;
    }
  }
}

STATIC
BOOLEAN
PathIsInside (
  CONST CHAR16  *Path,
  CONST CHAR16  *Dir
  )
{
  UINTN  Len = StrLen (Dir);

  if (StrnCmp (Path, Dir, Len) != 0 && StriCmp (Path, Dir) != 0) {
    //
    // case-insensitive prefix test (FAT/NTFS are case-insensitive)
    //
    UINTN  I;
    for (I = 0; I < Len; I++) {
      if (Fold (Path[I]) != Fold (Dir[I])) {
        return FALSE;
      }
    }
  }
  if (StrLen (Path) < Len) {
    return FALSE;
  }
  return (Path[Len] == 0 || Path[Len] == L'\\' || (Len > 0 && Dir[Len - 1] == L'\\'));
}

STATIC
VOID
PathJoin (
  CHAR16        *Out,
  UINTN         OutChars,
  CONST CHAR16  *Base,
  CONST CHAR16  *Name
  )
{
  UINTN  L;

  StrnCpyS (Out, OutChars, Base, OutChars - 1);
  L = StrLen (Out);
  if (L == 0 || Out[L - 1] != L'\\') {
    StrnCatS (Out, OutChars, L"\\", 1);
  }
  StrnCatS (Out, OutChars, Name, StrLen (Name));
}

STATIC
VOID
PathParent (
  CHAR16  *Path
  )
{
  UINTN  L = StrLen (Path);

  while (L > 1 && Path[L - 1] == L'\\') {
    Path[--L] = 0;
  }
  while (L > 1 && Path[L - 1] != L'\\') {
    L--;
  }
  if (L <= 1) {
    Path[0] = L'\\';
    Path[1] = 0;
  } else {
    Path[L - 1] = 0;
  }
}

STATIC
BOOLEAN
FsIsFat (
  FS_KIND  K
  )
{
  return (K == FsFat12 || K == FsFat16 || K == FsFat32);
}

STATIC
VOID
SanitizeFatName (
  CHAR16  *Name
  )
{
  UINTN  I;
  UINTN  L;

  for (I = 0; Name[I] != 0; I++) {
    CHAR16  C = Name[I];
    if (C < 0x20 || C == L'\\' || C == L'/' || C == L':' || C == L'*' || C == L'?' || C == L'"' || C == L'<' ||
        C == L'>' || C == L'|') {
      Name[I] = L'_';
    }
  }
  L = StrLen (Name);
  while (L > 1 && (Name[L - 1] == L' ' || Name[L - 1] == L'.')) {
    Name[--L] = 0;
  }
}

STATIC
VOID
ErrorAdd (
  CONST CHAR16  *Fmt,
  ...
  )
{
  VA_LIST  Args;

  mX.Failed++;
  if (mX.ErrCount < MAX_ERR) {
    VA_START (Args, Fmt);
    UnicodeVSPrint (mX.Err[mX.ErrCount], ERR_LEN * sizeof (CHAR16), Fmt, Args);
    VA_END (Args);
  }
  mX.ErrCount++;
}

//
// ---------------------------------------------------------------------------------------------------------------
// text UI primitives
// ---------------------------------------------------------------------------------------------------------------
//
STATIC
VOID
UiInit (
  VOID
  )
{
  UINTN  C;
  UINTN  R;

  if (gST->ConOut->Mode != NULL &&
      !EFI_ERROR (gST->ConOut->QueryMode (gST->ConOut, (UINTN)gST->ConOut->Mode->Mode, &C, &R)) &&
      C >= 30 && R >= 10) {
    mCols = (C > MAX_COLS) ? MAX_COLS : C;
    mRows = R;
  }
  gST->ConOut->EnableCursor (gST->ConOut, FALSE);
}

STATIC
VOID
UiPutAt (
  UINTN         Col,
  UINTN         Row,
  UINTN         Width,
  CONST CHAR16  *Text,
  UINTN         Attr
  )
{
  STATIC CHAR16  Buf[MAX_COLS + 2];
  UINTN          I = 0;

  if (Row >= mRows || Col >= mCols) {
    return;
  }
  if (Width > mCols - Col - ((Col + Width >= mCols) ? 1 : 0)) {
    Width = mCols - Col - 1;
  }
  if (Width > MAX_COLS) {
    Width = MAX_COLS;
  }
  if (Text != NULL) {
    for ( ; I < Width && Text[I] != 0; I++) {
      Buf[I] = (Text[I] < 0x20) ? L' ' : Text[I];
    }
  }
  for ( ; I < Width; I++) {
    Buf[I] = L' ';
  }
  Buf[Width] = 0;
  gST->ConOut->SetCursorPosition (gST->ConOut, Col, Row);
  gST->ConOut->SetAttribute (gST->ConOut, Attr);
  gST->ConOut->OutputString (gST->ConOut, Buf);
}

STATIC
VOID
UiPutLine (
  UINTN         Row,
  CONST CHAR16  *Text,
  UINTN         Attr
  )
{
  UiPutAt (0, Row, mCols - 1, Text, Attr);
}

STATIC
VOID
UiClear (
  VOID
  )
{
  gST->ConOut->SetAttribute (gST->ConOut, ATTR_NORMAL);
  gST->ConOut->ClearScreen (gST->ConOut);
  gST->ConOut->EnableCursor (gST->ConOut, FALSE);
}

//
// button bar on the last row; remembers hit boxes for touch
//
STATIC
VOID
UiButtons (
  UINTN         Row,
  CONST CHAR16  **Labels,
  CONST CMD     *Cmds,
  UINTN         Count
  )
{
  UINTN  I;
  UINTN  Col = 0;

  mButtonCount = 0;
  UiPutAt (0, Row, mCols - 1, NULL, ATTR_NORMAL);
  for (I = 0; I < Count && mButtonCount < ARRAY_SIZE (mButtons); I++) {
    UINTN  W = StrLen (Labels[I]) + 2;
    if (Col + W >= mCols) {
      break;
    }
    UiPutAt (Col, Row, W, Labels[I], ATTR_BUTTON);
    // UiPutAt pads from col 0 of Text; re-draw with leading space
    {
      CHAR16  Tmp[40];
      UnicodeSPrint (Tmp, sizeof (Tmp), L" %s ", Labels[I]);
      UiPutAt (Col, Row, W, Tmp, ATTR_BUTTON);
    }
    mButtons[mButtonCount].C0  = Col;
    mButtons[mButtonCount].C1  = Col + W - 1;
    mButtons[mButtonCount].Cmd = Cmds[I];
    mButtonCount++;
    Col += W + 1;
  }
}

STATIC
CMD
UiButtonHit (
  UINTN  Col
  )
{
  UINTN  I;

  for (I = 0; I < mButtonCount; I++) {
    if (Col >= mButtons[I].C0 && Col <= mButtons[I].C1 + 1) {
      return mButtons[I].Cmd;
    }
  }
  return CmdNone;
}

//
// ---------------------------------------------------------------------------------------------------------------
// input (keyboard, Switch buttons, touch)
// ---------------------------------------------------------------------------------------------------------------
//
STATIC
VOID
InputInit (
  VOID
  )
{
  EFI_HANDLE  *H = NULL;
  UINTN       N = 0;
  UINTN       I;

  mPtrCount = 0;
  if (EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiAbsolutePointerProtocolGuid, NULL, &N, &H)) || N == 0) {
    return;
  }
  for (I = 0; I < N && mPtrCount < MAX_PTRS; I++) {
    EFI_ABSOLUTE_POINTER_PROTOCOL  *P = NULL;
    if (!EFI_ERROR (gBS->HandleProtocol (H[I], &gEfiAbsolutePointerProtocolGuid, (VOID **)&P)) && P != NULL &&
        P->WaitForInput != NULL && P->Mode != NULL) {
      mPtrs[mPtrCount++] = P;
    }
  }
  FreePool (H);
}

STATIC
BOOLEAN
PointerToCell (
  EFI_ABSOLUTE_POINTER_PROTOCOL  *P,
  EFI_ABSOLUTE_POINTER_STATE     *S,
  UINTN                          *Col,
  UINTN                          *Row
  )
{
  UINT64  SpanX;
  UINT64  SpanY;
  UINT64  X;
  UINT64  Y;

  if (P->Mode->AbsoluteMaxX < P->Mode->AbsoluteMinX || P->Mode->AbsoluteMaxY < P->Mode->AbsoluteMinY) {
    return FALSE;
  }
  SpanX = P->Mode->AbsoluteMaxX - P->Mode->AbsoluteMinX + 1;
  SpanY = P->Mode->AbsoluteMaxY - P->Mode->AbsoluteMinY + 1;
  X = (S->CurrentX < P->Mode->AbsoluteMinX) ? 0 : (S->CurrentX - P->Mode->AbsoluteMinX);
  Y = (S->CurrentY < P->Mode->AbsoluteMinY) ? 0 : (S->CurrentY - P->Mode->AbsoluteMinY);
  if (X >= SpanX) {
    X = SpanX - 1;
  }
  if (Y >= SpanY) {
    Y = SpanY - 1;
  }
  *Col = (UINTN)((X * mCols) / SpanX);
  *Row = (UINTN)((Y * mRows) / SpanY);
  if (*Col >= mCols) {
    *Col = mCols - 1;
  }
  if (*Row >= mRows) {
    *Row = mRows - 1;
  }
  return TRUE;
}

/**
  Wait for one key press or one touch (press edge). TimeoutMs = 0 waits forever.
  Returns FALSE on timeout.
**/
STATIC
BOOLEAN
WaitInput (
  XINPUT  *In,
  UINTN   TimeoutMs
  )
{
  EFI_EVENT  Ev[1 + MAX_PTRS + 1];
  UINTN      N = 0;
  UINTN      Idx;
  UINTN      I;
  EFI_EVENT  Timer = NULL;

  ZeroMem (In, sizeof (*In));
  Ev[N++] = gST->ConIn->WaitForKey;
  for (I = 0; I < mPtrCount; I++) {
    Ev[N++] = mPtrs[I]->WaitForInput;
  }
  if (TimeoutMs != 0 && !EFI_ERROR (gBS->CreateEvent (EVT_TIMER, 0, NULL, NULL, &Timer))) {
    gBS->SetTimer (Timer, TimerRelative, (UINT64)TimeoutMs * 10000ULL);
    Ev[N++] = Timer;
  }

  for ( ; ;) {
    EFI_ABSOLUTE_POINTER_STATE  S;
    EFI_ABSOLUTE_POINTER_PROTOCOL *P;

    if (EFI_ERROR (gBS->WaitForEvent (N, Ev, &Idx))) {
      break;
    }
    if (Idx == 0) {
      EFI_INPUT_KEY  K;
      if (!EFI_ERROR (gST->ConIn->ReadKeyStroke (gST->ConIn, &K))) {
        In->Kind = XInKey;
        In->Scan = K.ScanCode;
        In->Ch   = K.UnicodeChar;
        mTouchLatch = FALSE;
        break;
      }
      continue;
    }
    if (Timer != NULL && Idx == N - 1) {
      mTouchLatch = FALSE;
      break;
    }
    P = mPtrs[Idx - 1];
    if (EFI_ERROR (P->GetState (P, &S))) {
      continue;
    }
    if ((S.ActiveButtons & 1) == 0) {
      mTouchLatch = FALSE;
      continue;
    }
    if (mTouchLatch) {
      continue;
    }
    if (PointerToCell (P, &S, &In->Col, &In->Row)) {
      mTouchLatch = TRUE;
      In->Kind = XInTouch;
      break;
    }
  }
  if (Timer != NULL) {
    gBS->SetTimer (Timer, TimerCancel, 0);
    gBS->CloseEvent (Timer);
  }
  return In->Kind != XInNone;
}

/** Non-blocking: TRUE when the user pressed any key or touched the screen. */
STATIC
BOOLEAN
InputPending (
  VOID
  )
{
  EFI_INPUT_KEY  K;
  BOOLEAN        Hit = FALSE;
  UINTN          I;

  while (!EFI_ERROR (gST->ConIn->ReadKeyStroke (gST->ConIn, &K))) {
    Hit = TRUE;
  }
  for (I = 0; I < mPtrCount; I++) {
    EFI_ABSOLUTE_POINTER_STATE  S;
    if (!EFI_ERROR (mPtrs[I]->GetState (mPtrs[I], &S))) {
      if ((S.ActiveButtons & 1) != 0) {
        Hit = TRUE;
      } else {
        mTouchLatch = FALSE;
      }
    }
  }
  return Hit;
}

STATIC
VOID
TickNotify (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  mTicks++;
}

//
// ---------------------------------------------------------------------------------------------------------------
// dialogs: menu, message, line input
// ---------------------------------------------------------------------------------------------------------------
//

/** Popup list. Returns the chosen index or -1 (Esc/back/tap outside). A tap on an item chooses it. */
STATIC
INTN
UiMenu (
  CONST CHAR16  *Title,
  CHAR16        **Items,
  UINTN         Count,
  UINTN         Initial
  )
{
  UINTN   Sel = (Initial < Count) ? Initial : 0;
  UINTN   Top = 0;
  UINTN   Width = StrLen (Title) + 4;
  UINTN   I;
  UINTN   Visible;
  UINTN   Col;
  UINTN   Row0;
  UINTN   Height;
  XINPUT  In;

  for (I = 0; I < Count; I++) {
    UINTN  W = StrLen (Items[I]) + 4;
    if (W > Width) {
      Width = W;
    }
  }
  if (Width > mCols - 3) {
    Width = mCols - 3;
  }
  Visible = Count;
  if (Visible > mRows - 6) {
    Visible = mRows - 6;
  }
  Height = Visible + 2;
  Col    = (mCols - Width) / 2;
  Row0   = (mRows - Height) / 2;

  for ( ; ;) {
    CHAR16  Tmp[MAX_COLS + 4];

    if (Sel < Top) {
      Top = Sel;
    }
    if (Sel >= Top + Visible) {
      Top = Sel - Visible + 1;
    }
    UnicodeSPrint (Tmp, sizeof (Tmp), L" %s", Title);
    UiPutAt (Col, Row0, Width, Tmp, ATTR_HEADER);
    for (I = 0; I < Visible; I++) {
      UINTN  Index = Top + I;
      UnicodeSPrint (Tmp, sizeof (Tmp), L" %c %s", (Index == Sel) ? L'>' : L' ', Items[Index]);
      UiPutAt (Col, Row0 + 1 + I, Width, Tmp, (Index == Sel) ? ATTR_POPSEL : ATTR_POPUP);
    }
    UiPutAt (Col, Row0 + 1 + Visible, Width, (Count > Visible) ? L" Up/Down, Enter" : L"", ATTR_POPUP);

    WaitInput (&In, 0);
    if (In.Kind == XInKey) {
      if (In.Scan == SCAN_UP) {
        Sel = (Sel == 0) ? Count - 1 : Sel - 1;
      } else if (In.Scan == SCAN_DOWN) {
        Sel = (Sel + 1) % Count;
      } else if (In.Scan == SCAN_HOME) {
        Sel = 0;
      } else if (In.Scan == SCAN_END) {
        Sel = Count - 1;
      } else if (In.Ch == CHAR_CARRIAGE_RETURN) {
        return (INTN)Sel;
      } else if (In.Scan == SCAN_ESC || In.Ch == CHAR_BACKSPACE || In.Ch == L'q' || In.Ch == L'Q') {
        return -1;
      }
    } else if (In.Kind == XInTouch) {
      if (In.Row >= Row0 + 1 && In.Row < Row0 + 1 + Visible && In.Col >= Col && In.Col < Col + Width) {
        return (INTN)(Top + In.Row - Row0 - 1);
      }
      return -1;
    }
  }
}

STATIC
VOID
UiMessage (
  CONST CHAR16  *Title,
  CHAR16        **Lines,
  UINTN         Count,
  UINTN         Attr
  )
{
  UINTN   Width = StrLen (Title) + 4;
  UINTN   I;
  UINTN   Col;
  UINTN   Row0;
  UINTN   Visible = Count;
  XINPUT  In;

  for (I = 0; I < Count; I++) {
    UINTN  W = StrLen (Lines[I]) + 4;
    if (W > Width) {
      Width = W;
    }
  }
  if (Width > mCols - 3) {
    Width = mCols - 3;
  }
  if (Visible > mRows - 6) {
    Visible = mRows - 6;
  }
  Col  = (mCols - Width) / 2;
  Row0 = (mRows - (Visible + 3)) / 2;
  UiPutAt (Col, Row0, Width, Title, ATTR_HEADER);
  for (I = 0; I < Visible; I++) {
    CHAR16  Tmp[MAX_COLS + 4];
    UnicodeSPrint (Tmp, sizeof (Tmp), L" %s", Lines[I]);
    UiPutAt (Col, Row0 + 1 + I, Width, Tmp, Attr);
  }
  UiPutAt (Col, Row0 + 1 + Visible, Width, L" (any key / tap)", ATTR_POPUP);
  UiPutAt (Col, Row0 + 2 + Visible, Width, L"", ATTR_POPUP);
  while (WaitInput (&In, 0) && In.Kind == XInNone) {
  }
}

/** Line editor. Returns FALSE when cancelled. A tap accepts the current text. */
STATIC
BOOLEAN
UiReadLine (
  CONST CHAR16  *Prompt,
  CHAR16        *Buf,
  UINTN         MaxChars
  )
{
  UINTN   Len = StrLen (Buf);
  XINPUT  In;

  for ( ; ;) {
    CHAR16  Tmp[MAX_COLS + 4];

    UnicodeSPrint (Tmp, sizeof (Tmp), L" %s %s_", Prompt, Buf);
    UiPutLine (mRows - 2, Tmp, ATTR_POPSEL);
    UiPutLine (mRows - 1, L" Enter/tap = OK, Esc = cancel, Backspace = delete", ATTR_POPUP);
    WaitInput (&In, 0);
    if (In.Kind == XInTouch) {
      return TRUE;
    }
    if (In.Kind != XInKey) {
      continue;
    }
    if (In.Ch == CHAR_CARRIAGE_RETURN) {
      return Len > 0;
    }
    if (In.Scan == SCAN_ESC) {
      return FALSE;
    }
    if (In.Ch == CHAR_BACKSPACE) {
      if (Len > 0) {
        Buf[--Len] = 0;
      }
    } else if (In.Ch >= 0x20 && Len + 1 < MaxChars) {
      Buf[Len++] = In.Ch;
      Buf[Len]   = 0;
    }
  }
}

//
// ---------------------------------------------------------------------------------------------------------------
// volumes
// ---------------------------------------------------------------------------------------------------------------
//
STATIC
BOOLEAN
Same (
  CONST UINT8  *B,
  UINTN        Off,
  CONST CHAR8  *Text,
  UINTN        Len
  )
{
  return CompareMem (B + Off, Text, Len) == 0;
}

STATIC
FS_KIND
DetectFs (
  EFI_HANDLE  Handle,
  UINT32      *BlockSize
  )
{
  EFI_BLOCK_IO_PROTOCOL  *Bio = NULL;
  UINT32                 Bs;
  UINT64                 Blocks;
  UINTN                  Bytes;
  UINT8                  *Raw;
  UINT8                  *B;
  UINTN                  Align;
  FS_KIND                Kind = FsUnknown;

  *BlockSize = 0;
  if (EFI_ERROR (gBS->HandleProtocol (Handle, &gEfiBlockIoProtocolGuid, (VOID **)&Bio)) || Bio == NULL ||
      Bio->Media == NULL || !Bio->Media->MediaPresent || Bio->Media->BlockSize == 0) {
    return FsUnknown;
  }
  Bs = Bio->Media->BlockSize;
  *BlockSize = Bs;
  Blocks = (0x10100 + Bs - 1) / Bs;
  if (Blocks > (UINT64)Bio->Media->LastBlock + 1) {
    Blocks = (UINT64)Bio->Media->LastBlock + 1;
  }
  Bytes = (UINTN)(Blocks * Bs);
  if (Bytes < 0x600) {
    return FsUnknown;
  }
  Align = (Bio->Media->IoAlign > 1) ? Bio->Media->IoAlign : 1;
  Raw = AllocateZeroPool (Bytes + Align);
  if (Raw == NULL) {
    return FsUnknown;
  }
  B = (UINT8 *)(((UINTN)Raw + Align - 1) & ~((UINTN)Align - 1));
  if (EFI_ERROR (Bio->ReadBlocks (Bio, Bio->Media->MediaId, 0, Bytes, B))) {
    FreePool (Raw);
    return FsUnknown;
  }

  if (Same (B, 3, "NTFS    ", 8)) {
    Kind = FsNtfs;
  } else if (Same (B, 3, "EXFAT   ", 8)) {
    Kind = FsExFat;
  } else if (Same (B, 0, "XFSB", 4)) {
    Kind = FsXfs;
  } else if (Bytes >= 0x10048 && Same (B, 0x10040, "_BHRfS_M", 8)) {
    Kind = FsBtrfs;
  } else if (Bytes > 0x43A && B[0x438] == 0x53 && B[0x439] == 0xEF) {
    UINT32  Compat   = *(UINT32 *)(B + 0x45C);
    UINT32  Incompat = *(UINT32 *)(B + 0x460);
    if ((Incompat & (0x40 | 0x80 | 0x200)) != 0) {
      Kind = FsExt4;
    } else if ((Compat & 0x4) != 0) {
      Kind = FsExt3;
    } else {
      Kind = FsExt2;
    }
  } else if (Bytes > 0x404 && *(UINT32 *)(B + 0x400) == 0xF2F52010U) {
    Kind = FsF2fs;
  } else if (Bytes > 0x404 && *(UINT32 *)(B + 0x400) == 0xE0F5E1E2U) {
    Kind = FsErofs;
  } else if (Bytes >= 0x8006 && Same (B, 0x8001, "CD001", 5)) {
    Kind = FsIso9660;
  } else if (Bytes > 0x402 && ((B[0x400] == 'H' && (B[0x401] == '+' || B[0x401] == 'X')))) {
    Kind = FsHfsPlus;
  } else if (B[510] == 0x55 && B[511] == 0xAA) {
    if (Same (B, 0x52, "FAT32   ", 8)) {
      Kind = FsFat32;
    } else if (Same (B, 0x36, "FAT16   ", 8)) {
      Kind = FsFat16;
    } else if (Same (B, 0x36, "FAT12   ", 8)) {
      Kind = FsFat12;
    } else if (B[0] == 0xEB || B[0] == 0xE9) {
      Kind = FsFat16;       // FAT without a usable type string; treat as FAT
    }
  }
  FreePool (Raw);
  return Kind;
}

STATIC
VOID
DescribeBus (
  EFI_HANDLE  Handle,
  CHAR16      *Out,
  UINTN       OutChars,
  BOOLEAN     *IsFirmware
  )
{
  EFI_DEVICE_PATH_PROTOCOL  *Dp = DevicePathFromHandle (Handle);
  CONST CHAR16              *Name = NULL;
  UINT8                     UsbPort = 0xFF;
  BOOLEAN                   HasHardware = FALSE;

  *IsFirmware = FALSE;
  for ( ; Dp != NULL && !IsDevicePathEnd (Dp); Dp = NextDevicePathNode (Dp)) {
    if (DevicePathType (Dp) == MESSAGING_DEVICE_PATH) {
      switch (DevicePathSubType (Dp)) {
        case MSG_USB_DP:
          Name    = L"USB";
          UsbPort = ((USB_DEVICE_PATH *)Dp)->ParentPortNumber;
          break;
        case MSG_USB_CLASS_DP:
          Name = L"USB";
          break;
        case MSG_SD_DP:
          Name = L"SD";
          break;
        case MSG_EMMC_DP:
          Name = L"eMMC";
          break;
        case MSG_NVME_NAMESPACE_DP:
          Name = L"NVMe";
          break;
        case MSG_SATA_DP:
          Name = L"SATA";
          break;
        case MSG_SCSI_DP:
          if (Name == NULL) {
            Name = L"SCSI";
          }
          break;
        default:
          break;
      }
    } else if (DevicePathType (Dp) == MEDIA_DEVICE_PATH && DevicePathSubType (Dp) == MEDIA_PIWG_FW_VOL_DP) {
      *IsFirmware = TRUE;
    } else if (DevicePathType (Dp) == MEDIA_DEVICE_PATH && DevicePathSubType (Dp) == MEDIA_PIWG_FW_FILE_DP) {
      *IsFirmware = TRUE;
    } else if (DevicePathType (Dp) == HARDWARE_DEVICE_PATH) {
      HasHardware = TRUE;
    }
  }
  if (Name == NULL) {
    Name = HasHardware ? L"Disk" : L"?";
  }
  if (UsbPort != 0xFF) {
    UnicodeSPrint (Out, OutChars * sizeof (CHAR16), L"USB%u", (UINT32)UsbPort);
  } else {
    StrnCpyS (Out, OutChars, Name, OutChars - 1);
  }
}

STATIC
VOID
VolumesFree (
  VOID
  )
{
  if (mVols != NULL) {
    FreePool (mVols);
  }
  mVols     = NULL;
  mVolCount = 0;
}

STATIC
VOID
VolumesLoad (
  VOID
  )
{
  EFI_HANDLE  *H = NULL;
  UINTN       N = 0;
  UINTN       I;

  VolumesFree ();
  if (EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiSimpleFileSystemProtocolGuid, NULL, &N, &H)) || N == 0) {
    return;
  }
  mVols = AllocateZeroPool (N * sizeof (VOLUME));
  if (mVols == NULL) {
    FreePool (H);
    return;
  }
  for (I = 0; I < N; I++) {
    VOLUME                           *V = &mVols[mVolCount];
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *Fs = NULL;
    EFI_FILE_PROTOCOL                *Root = NULL;
    EFI_FILE_SYSTEM_INFO             *Info = NULL;
    UINTN                            InfoSize = 0;
    BOOLEAN                          Firmware;
    EFI_BLOCK_IO_PROTOCOL            *Bio = NULL;

    if (EFI_ERROR (gBS->HandleProtocol (H[I], &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs)) || Fs == NULL) {
      continue;
    }
    DescribeBus (H[I], V->Bus, ARRAY_SIZE (V->Bus), &Firmware);
    if (Firmware) {
      continue;                      // the firmware volume itself is not something to copy from
    }
    V->Handle = H[I];
    V->Fs     = Fs;
    V->Kind   = DetectFs (H[I], &V->BlockSize);
    StrCpyS (V->Label, ARRAY_SIZE (V->Label), L"");
    if (!EFI_ERROR (Fs->OpenVolume (Fs, &Root)) && Root != NULL) {
      if (Root->GetInfo (Root, &gEfiFileSystemInfoGuid, &InfoSize, NULL) == EFI_BUFFER_TOO_SMALL) {
        Info = AllocatePool (InfoSize);
        if (Info != NULL && !EFI_ERROR (Root->GetInfo (Root, &gEfiFileSystemInfoGuid, &InfoSize, Info))) {
          V->HaveInfo = TRUE;
          V->Size     = Info->VolumeSize;
          V->Free     = Info->FreeSpace;
          V->ReadOnly = Info->ReadOnly;
          StrnCpyS (V->Label, ARRAY_SIZE (V->Label), Info->VolumeLabel, ARRAY_SIZE (V->Label) - 1);
        }
        if (Info != NULL) {
          FreePool (Info);
        }
      }
      Root->Close (Root);
    }
    if (!EFI_ERROR (gBS->HandleProtocol (H[I], &gEfiBlockIoProtocolGuid, (VOID **)&Bio)) && Bio != NULL &&
        Bio->Media != NULL && Bio->Media->ReadOnly) {
      V->ReadOnly = TRUE;
    }
    if (V->Kind >= FsNtfs) {
      V->ReadOnly = TRUE;            // EfiFs / ISO / HFS+ are read-only
    }
    mVolCount++;
  }
  FreePool (H);
}

STATIC
VOID
ConnectAll (
  VOID
  )
{
  UINTN  Pass;

  for (Pass = 0; Pass < 2; Pass++) {
    EFI_HANDLE  *H = NULL;
    UINTN       N = 0;
    UINTN       I;

    if (!EFI_ERROR (gBS->LocateHandleBuffer (AllHandles, NULL, NULL, &N, &H))) {
      for (I = 0; I < N; I++) {
        gBS->ConnectController (H[I], NULL, NULL, TRUE);
      }
      FreePool (H);
    }
    gBS->Stall (400000);
  }
}

STATIC
VOID
VolumeLine (
  UINTN   Index,
  VOLUME  *V,
  CHAR16  *Out,
  UINTN   OutChars
  )
{
  CHAR16  Size[24];
  CHAR16  Free[24];

  FmtSize (V->Size, Size, ARRAY_SIZE (Size));
  FmtSize (V->Free, Free, ARRAY_SIZE (Free));
  UnicodeSPrint (
    Out, OutChars * sizeof (CHAR16), L" %2u %-6s %-8s %-2s %11s %11s  %s",
    (UINT32)(Index + 1), V->Bus, mFsName[V->Kind], V->ReadOnly ? L"RO" : L"RW",
    V->HaveInfo ? Size : L"-", V->HaveInfo ? Free : L"-", V->Label
    );
}

//
// ---------------------------------------------------------------------------------------------------------------
// files / directories
// ---------------------------------------------------------------------------------------------------------------
//
STATIC
EFI_STATUS
OpenRoot (
  VOLUME             *V,
  EFI_FILE_PROTOCOL  **Root
  )
{
  return V->Fs->OpenVolume (V->Fs, Root);
}

STATIC
EFI_STATUS
OpenDirPath (
  VOLUME             *V,
  CONST CHAR16       *Path,
  UINT64             Mode,
  EFI_FILE_PROTOCOL  **Dir
  )
{
  EFI_FILE_PROTOCOL  *Root;
  EFI_STATUS         Status;

  *Dir = NULL;
  Status = OpenRoot (V, &Root);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  if (StrCmp (Path, L"\\") == 0) {
    *Dir = Root;                    // the root handle itself is the directory
    return EFI_SUCCESS;
  }
  Status = Root->Open (Root, Dir, (CHAR16 *)Path, Mode, 0);
  Root->Close (Root);
  return Status;
}

STATIC
EFI_FILE_INFO *
GetFileInfo (
  EFI_FILE_PROTOCOL  *F
  )
{
  UINTN          Size = 0;
  EFI_FILE_INFO  *Info;

  if (F->GetInfo (F, &gEfiFileInfoGuid, &Size, NULL) != EFI_BUFFER_TOO_SMALL || Size == 0) {
    return NULL;
  }
  Info = AllocatePool (Size);
  if (Info == NULL) {
    return NULL;
  }
  if (EFI_ERROR (F->GetInfo (F, &gEfiFileInfoGuid, &Size, Info))) {
    FreePool (Info);
    return NULL;
  }
  return Info;
}

STATIC
VOID
DirFree (
  VOID
  )
{
  UINTN  I;

  for (I = 0; I < mEntCount; I++) {
    FreePool (mEnt[I].Name);
  }
  if (mEnt != NULL) {
    FreePool (mEnt);
  }
  mEnt      = NULL;
  mEntCount = 0;
  mEntCap   = 0;
}

STATIC
INTN
EntCompare (
  CONST DIRENT  *A,
  CONST DIRENT  *B
  )
{
  if (A->IsDir != B->IsDir) {
    return A->IsDir ? -1 : 1;
  }
  return StriCmp (A->Name, B->Name);
}

STATIC
VOID
EntSort (
  VOID
  )
{
  DIRENT  *Tmp;
  UINTN   Width;
  UINTN   I;
  UINTN   L;
  UINTN   M;
  UINTN   R;
  UINTN   A;
  UINTN   B;
  UINTN   K;
  DIRENT  *Src;
  DIRENT  *Dst;

  if (mEntCount < 2) {
    return;
  }
  Tmp = AllocatePool (mEntCount * sizeof (DIRENT));
  if (Tmp == NULL) {
    return;
  }
  Src = mEnt;
  Dst = Tmp;
  for (Width = 1; Width < mEntCount; Width *= 2) {
    for (I = 0; I < mEntCount; I += 2 * Width) {
      L = I;
      M = (I + Width < mEntCount) ? I + Width : mEntCount;
      R = (I + 2 * Width < mEntCount) ? I + 2 * Width : mEntCount;
      A = L;
      B = M;
      for (K = L; K < R; K++) {
        if (A < M && (B >= R || EntCompare (&Src[A], &Src[B]) <= 0)) {
          Dst[K] = Src[A++];
        } else {
          Dst[K] = Src[B++];
        }
      }
    }
    {
      DIRENT  *S = Src;
      Src = Dst;
      Dst = S;
    }
  }
  if (Src != mEnt) {
    CopyMem (mEnt, Src, mEntCount * sizeof (DIRENT));
  }
  FreePool (Tmp);
}

STATIC
EFI_STATUS
DirLoad (
  VOLUME        *V,
  CONST CHAR16  *Path
  )
{
  EFI_FILE_PROTOCOL  *Dir;
  EFI_STATUS         Status;
  UINTN              BufSize = 4096;
  UINT8              *Buf;

  DirFree ();
  Status = OpenDirPath (V, Path, EFI_FILE_MODE_READ, &Dir);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  Buf = AllocatePool (BufSize);
  if (Buf == NULL) {
    Dir->Close (Dir);
    return EFI_OUT_OF_RESOURCES;
  }
  for ( ; ;) {
    UINTN          Size = BufSize;
    EFI_FILE_INFO  *Info;

    Status = Dir->Read (Dir, &Size, Buf);
    if (Status == EFI_BUFFER_TOO_SMALL) {
      FreePool (Buf);
      BufSize = Size + 256;
      Buf = AllocatePool (BufSize);
      if (Buf == NULL) {
        Status = EFI_OUT_OF_RESOURCES;
        break;
      }
      continue;
    }
    if (EFI_ERROR (Status) || Size == 0) {
      Status = EFI_SUCCESS;
      break;
    }
    Info = (EFI_FILE_INFO *)Buf;
    if (StrCmp (Info->FileName, L".") == 0 || StrCmp (Info->FileName, L"..") == 0) {
      continue;
    }
    if (mEntCount == mEntCap) {
      UINTN   NewCap = (mEntCap == 0) ? 64 : mEntCap * 2;
      DIRENT  *NewEnt = AllocatePool (NewCap * sizeof (DIRENT));
      if (NewEnt == NULL) {
        Status = EFI_OUT_OF_RESOURCES;
        break;
      }
      if (mEnt != NULL) {
        CopyMem (NewEnt, mEnt, mEntCount * sizeof (DIRENT));
        FreePool (mEnt);
      }
      mEnt    = NewEnt;
      mEntCap = NewCap;
    }
    mEnt[mEntCount].Name = AllocateCopyPool (StrSize (Info->FileName), Info->FileName);
    if (mEnt[mEntCount].Name == NULL) {
      Status = EFI_OUT_OF_RESOURCES;
      break;
    }
    mEnt[mEntCount].Size      = Info->FileSize;
    mEnt[mEntCount].IsDir     = (BOOLEAN)((Info->Attribute & EFI_FILE_DIRECTORY) != 0);
    mEnt[mEntCount].Marked    = FALSE;
    mEnt[mEntCount].Attribute = Info->Attribute;
    CopyMem (&mEnt[mEntCount].Mod, &Info->ModificationTime, sizeof (EFI_TIME));
    mEntCount++;
  }
  FreePool (Buf);
  Dir->Close (Dir);
  EntSort ();
  return Status;
}

//
// ---------------------------------------------------------------------------------------------------------------
// clipboard
// ---------------------------------------------------------------------------------------------------------------
//
STATIC
VOID
ClipClear (
  VOID
  )
{
  UINTN  I;

  for (I = 0; I < mClipCount; I++) {
    FreePool (mClip[I].Parent);
    FreePool (mClip[I].Name);
  }
  if (mClip != NULL) {
    FreePool (mClip);
  }
  mClip      = NULL;
  mClipCount = 0;
  mClipBytes = 0;
}

STATIC
VOID
ClipLine (
  CHAR16  *Out,
  UINTN   OutChars
  )
{
  CHAR16  Size[24];

  if (mClipCount == 0) {
    UnicodeSPrint (Out, OutChars * sizeof (CHAR16), L"Clipboard: empty");
  } else {
    FmtSize (mClipBytes, Size, ARRAY_SIZE (Size));
    UnicodeSPrint (Out, OutChars * sizeof (CHAR16), L"Clipboard: %u item(s), files %s (folders counted at paste)",
                   (UINT32)mClipCount, Size);
  }
}

//
// ---------------------------------------------------------------------------------------------------------------
// transfer engine
// ---------------------------------------------------------------------------------------------------------------
//
STATIC
VOID
XferDraw (
  BOOLEAN  Force
  )
{
  CHAR16  A[MAX_COLS + 4];
  CHAR16  S1[24];
  CHAR16  S2[24];
  CHAR16  S3[24];
  UINTN   Pct;
  UINTN   BarW;
  UINTN   Fill;
  UINTN   I;
  UINT64  Speed;
  UINTN   Eta = 0;

  if (!Force && mTicks == mX.LastDrawTick) {
    return;
  }
  mX.LastDrawTick = mTicks;

  Pct = (mX.TotalWork == 0) ? 0 : (UINTN)((mX.DoneWork * 100) / mX.TotalWork);
  if (Pct > 100) {
    Pct = 100;
  }
  Speed = (mTicks == 0) ? 0 : (mX.DoneWork * 4) / mTicks;
  if (Speed != 0 && mX.TotalWork > mX.DoneWork) {
    Eta = (UINTN)((mX.TotalWork - mX.DoneWork) / Speed);
  }

  UiPutLine (0, L" StorageXfer - copying", ATTR_TITLE);
  UnicodeSPrint (A, sizeof (A), L" %s: %s", mX.Verifying ? L"Verifying" : L"Copying", mX.Cur);
  UiPutLine (2, A, ATTR_NORMAL);
  FmtSize (mX.CurDone, S1, ARRAY_SIZE (S1));
  FmtSize (mX.CurSize, S2, ARRAY_SIZE (S2));
  UnicodeSPrint (A, sizeof (A), L" This file: %s / %s", S1, S2);
  UiPutLine (3, A, ATTR_NORMAL);
  UnicodeSPrint (A, sizeof (A), L" Files: %u / %u   skipped %u   failed %u", (UINT32)mX.DoneFiles, (UINT32)mX.TotalFiles,
                 (UINT32)mX.Skipped, (UINT32)mX.Failed);
  UiPutLine (4, A, (mX.Failed != 0) ? ATTR_ERROR : ATTR_NORMAL);

  BarW = (mCols > 14) ? mCols - 14 : 10;
  if (BarW > 100) {
    BarW = 100;
  }
  Fill = (BarW * Pct) / 100;
  A[0] = L' ';
  A[1] = L'[';
  for (I = 0; I < BarW; I++) {
    A[2 + I] = (I < Fill) ? L'#' : L'.';
  }
  A[2 + BarW] = L']';
  UnicodeSPrint (A + 3 + BarW, 12 * sizeof (CHAR16), L" %3u%%", (UINT32)Pct);
  UiPutLine (6, A, ATTR_GOOD);

  FmtSize (Speed, S3, ARRAY_SIZE (S3));
  UnicodeSPrint (A, sizeof (A), L" Speed %s/s   elapsed %u:%02u   left about %u:%02u", S3,
                 (UINT32)(mTicks / 240), (UINT32)((mTicks / 4) % 60), (UINT32)(Eta / 60), (UINT32)(Eta % 60));
  UiPutLine (7, A, ATTR_NORMAL);
  UiPutLine (9, L" Press any key or tap the screen to pause / cancel", ATTR_NORMAL);
}

/** Called regularly from the copy loops. Returns TRUE when the transfer must stop. */
STATIC
BOOLEAN
XferPoll (
  VOID
  )
{
  if (mX.Cancel) {
    return TRUE;
  }
  if (mTicks != mX.LastDrawTick) {
    XferDraw (FALSE);
    if (InputPending ()) {
      CHAR16  *Items[2];
      INTN    Sel;

      Items[0] = L"Continue";
      Items[1] = L"Cancel the transfer";
      Sel = UiMenu (L"Transfer paused", Items, 2, 0);
      if (Sel == 1) {
        mX.Cancel = TRUE;
      }
      UiClear ();
      XferDraw (TRUE);
    }
  }
  return mX.Cancel;
}

STATIC
BOOLEAN
ExistsIn (
  EFI_FILE_PROTOCOL  *Dir,
  CONST CHAR16       *Name,
  BOOLEAN            *IsDir
  )
{
  EFI_FILE_PROTOCOL  *F = NULL;
  EFI_FILE_INFO      *Info;

  if (EFI_ERROR (Dir->Open (Dir, &F, (CHAR16 *)Name, EFI_FILE_MODE_READ, 0)) || F == NULL) {
    return FALSE;
  }
  *IsDir = FALSE;
  Info = GetFileInfo (F);
  if (Info != NULL) {
    *IsDir = (BOOLEAN)((Info->Attribute & EFI_FILE_DIRECTORY) != 0);
    FreePool (Info);
  }
  F->Close (F);
  return TRUE;
}

STATIC
VOID
UniqueName (
  EFI_FILE_PROTOCOL  *Dir,
  CONST CHAR16       *Name,
  CONST CHAR16       *Suffix,
  CHAR16             *Out,
  UINTN              OutChars
  )
{
  CHAR16  Test[340];
  UINTN   Dot = 0;
  UINTN   L = StrLen (Name);
  UINTN   I;
  UINTN   N;
  BOOLEAN IsDir;

  for (I = L; I > 1; I--) {
    if (Name[I - 1] == L'.') {
      Dot = I - 1;
      break;
    }
  }
  for (N = 1; N < 1000; N++) {
    if (Dot != 0) {
      UnicodeSPrint (Out, OutChars * sizeof (CHAR16), L"%.*s (%u)%s", (UINTN)Dot, Name, (UINT32)N, Name + Dot);
    } else {
      UnicodeSPrint (Out, OutChars * sizeof (CHAR16), L"%s (%u)", Name, (UINT32)N);
    }
    UnicodeSPrint (Test, sizeof (Test), L"%s%s", Out, Suffix);
    if (!ExistsIn (Dir, Test, &IsDir)) {
      return;
    }
  }
}

STATIC
EFI_STATUS
ReadWholeFileCrc (
  EFI_FILE_PROTOCOL  *F,
  UINT64             Expect,
  UINT32             *Crc,
  BOOLEAN            ProgressWork
  )
{
  UINT64  Done = 0;

  *Crc = 0;
  F->SetPosition (F, 0);
  for ( ; ;) {
    UINTN       N = mX.BufSize;
    EFI_STATUS  Status = F->Read (F, &N, mX.Buf);

    if (EFI_ERROR (Status)) {
      return Status;
    }
    if (N == 0) {
      break;
    }
    *Crc = CrcUpdate (*Crc, mX.Buf, N);
    Done += N;
    if (ProgressWork) {
      mX.DoneWork += N;
      mX.CurDone   = Done;
      if (XferPoll ()) {
        return EFI_ABORTED;
      }
    }
  }
  return (Done == Expect) ? EFI_SUCCESS : EFI_VOLUME_CORRUPTED;
}

/**
  Copy Len bytes (or until EOF when Len == MAX_UINT64) from Src's current position into a new file DstName.
**/
//
// Last line of defence before an existing destination file is deleted: on the SAME volume, a file with the source's name,
// size, creation and modification time (copies keep the times) is taken to be the source itself, reached through a path
// that PathSame did not match. Replacing it would delete the only copy. Not replacing an identical file loses nothing.
//
STATIC
BOOLEAN
LooksLikeSource (
  EFI_FILE_PROTOCOL  *Old,
  EFI_FILE_INFO      *SrcInfo
  )
{
  EFI_FILE_INFO  *O;
  BOOLEAN        R = FALSE;

  if (!mX.SrcSameVol || (SrcInfo == NULL)) {
    return FALSE;
  }
  O = GetFileInfo (Old);
  if (O == NULL) {
    return TRUE;                     // cannot tell: keep the file
  }
  if (StriCmp (O->FileName, SrcInfo->FileName) == 0 && O->FileSize == SrcInfo->FileSize &&
      CompareMem (&O->ModificationTime, &SrcInfo->ModificationTime, sizeof (EFI_TIME)) == 0 &&
      CompareMem (&O->CreateTime, &SrcInfo->CreateTime, sizeof (EFI_TIME)) == 0) {
    R = TRUE;
  }
  FreePool (O);
  return R;
}

STATIC
EFI_STATUS
XferWritePart (
  EFI_FILE_PROTOCOL  *Src,
  EFI_FILE_PROTOCOL  *DstDir,
  CONST CHAR16       *DstName,
  UINT64             Len,
  EFI_FILE_INFO      *SrcInfo,
  UINT64             *Written
  )
{
  EFI_FILE_PROTOCOL  *Dst = NULL;
  EFI_STATUS         Status;
  UINT32             Crc = 0;
  UINT64             Done = 0;

  *Written = 0;
  {
    //
    // EFI_FILE_MODE_CREATE on an existing name opens it without truncating, which would leave the old tail behind.
    // Whether replacing is allowed was decided earlier (conflict prompt), so remove the old file first.
    //
    EFI_FILE_PROTOCOL  *Old = NULL;
    if (!EFI_ERROR (DstDir->Open (DstDir, &Old, (CHAR16 *)DstName, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0)) &&
        Old != NULL) {
      if (LooksLikeSource (Old, SrcInfo)) {
        Old->Close (Old);
        ErrorAdd (L"%s: same file on the same volume, not replaced", DstName);
        return EFI_ACCESS_DENIED;
      }
      Status = Old->Delete (Old);
      if (Status != EFI_SUCCESS) {            // EFI_WARN_DELETE_FAILURE (e.g. read-only file) is not an EFI_ERROR
        ErrorAdd (L"replace %s: %r", DstName, (Status == EFI_WARN_DELETE_FAILURE) ? EFI_ACCESS_DENIED : Status);
        return EFI_ACCESS_DENIED;
      }
    }
  }
  Status = DstDir->Open (DstDir, &Dst, (CHAR16 *)DstName, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0);
  if (EFI_ERROR (Status) || Dst == NULL) {
    ErrorAdd (L"create %s: %r", DstName, Status);
    return Status;
  }
  while (Done < Len) {
    UINTN  Want = mX.BufSize;
    UINTN  N;

    if (Len != MAX_UINT64 && Len - Done < Want) {
      Want = (UINTN)(Len - Done);
    }
    N = Want;
    Status = Src->Read (Src, &N, mX.Buf);
    if (EFI_ERROR (Status)) {
      ErrorAdd (L"read %s: %r", mX.Cur, Status);
      goto Fail;
    }
    if (N == 0) {
      break;
    }
    Crc = CrcUpdate (Crc, mX.Buf, N);
    {
      UINTN  W = N;
      Status = Dst->Write (Dst, &W, mX.Buf);
      if (EFI_ERROR (Status) || W != N) {
        ErrorAdd (L"write %s: %r%s", DstName, EFI_ERROR (Status) ? Status : EFI_VOLUME_FULL,
                  EFI_ERROR (Status) ? L"" : L" (short write / disk full?)");
        Status = EFI_ERROR (Status) ? Status : EFI_VOLUME_FULL;
        goto Fail;
      }
    }
    Done          += N;
    mX.DoneWork   += N;
    mX.CopiedBytes += N;
    mX.CurDone    += N;
    if (XferPoll ()) {
      Status = EFI_ABORTED;
      goto Fail;
    }
  }
  Dst->Flush (Dst);

  //
  // keep the time stamps of the source (best effort)
  //
  if (SrcInfo != NULL) {
    EFI_FILE_INFO  *D = GetFileInfo (Dst);
    if (D != NULL) {
      CopyMem (&D->CreateTime, &SrcInfo->CreateTime, sizeof (EFI_TIME));
      CopyMem (&D->LastAccessTime, &SrcInfo->LastAccessTime, sizeof (EFI_TIME));
      CopyMem (&D->ModificationTime, &SrcInfo->ModificationTime, sizeof (EFI_TIME));
      Dst->SetInfo (Dst, &gEfiFileInfoGuid, (UINTN)D->Size, D);
      FreePool (D);
    }
  }

  if (mX.Verify) {
    UINT32  Back = 0;
    Dst->Flush (Dst);
    Dst->Close (Dst);
    Dst = NULL;
    mX.Verifying = TRUE;
    mX.CurDone   = 0;
    XferDraw (TRUE);
    Status = DstDir->Open (DstDir, &Dst, (CHAR16 *)DstName, EFI_FILE_MODE_READ, 0);
    if (!EFI_ERROR (Status)) {
      Status = ReadWholeFileCrc (Dst, Done, &Back, TRUE);
    }
    mX.Verifying = FALSE;
    if (Status == EFI_ABORTED) {
      goto Fail;
    }
    if (EFI_ERROR (Status) || Back != Crc) {
      ErrorAdd (L"verify %s: %s", DstName, EFI_ERROR (Status) ? L"read-back failed" : L"CRC32 differs");
      if (Dst != NULL) {
        Dst->Close (Dst);
        Dst = NULL;
      }
      //
      // remove the bad copy through a writable handle
      //
      if (!EFI_ERROR (DstDir->Open (DstDir, &Dst, (CHAR16 *)DstName, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0))) {
        Dst->Delete (Dst);
        Dst = NULL;
      }
      mX.CopiedBytes -= (mX.CopiedBytes >= Done) ? Done : mX.CopiedBytes;
      return EFI_CRC_ERROR;
    }
  }
  if (Dst != NULL) {
    Dst->Close (Dst);
  }
  *Written = Done;
  return EFI_SUCCESS;

Fail:
  if (Dst != NULL) {
    Dst->Delete (Dst);           // never leave a half-written file behind
  }
  mX.CopiedBytes -= (mX.CopiedBytes >= Done) ? Done : mX.CopiedBytes;
  return Status;
}

STATIC
VOID
XferCopyFile (
  EFI_FILE_PROTOCOL  *SrcDir,
  EFI_FILE_PROTOCOL  *DstDir,
  CONST CHAR16       *SrcName,
  CONST CHAR16       *Display
  )
{
  EFI_FILE_PROTOCOL  *Src = NULL;
  EFI_FILE_INFO      *Info;
  EFI_STATUS         Status;
  UINT64             Size;
  CHAR16             Final[300];
  CHAR16             PartName[320];
  CHAR16             ConflictName[320];
  BOOLEAN            IsDir;
  UINTN              Parts = 1;
  UINTN              P;
  BOOLEAN            NeedSplit;
  UINT64             Remaining;
  BOOLEAN            SameDir = mX.SameDir;

  mX.SameDir = FALSE;
  StrnCpyS (mX.Cur, ARRAY_SIZE (mX.Cur), Display, ARRAY_SIZE (mX.Cur) - 1);
  Status = SrcDir->Open (SrcDir, &Src, (CHAR16 *)SrcName, EFI_FILE_MODE_READ, 0);
  if (EFI_ERROR (Status) || Src == NULL) {
    ErrorAdd (L"open %s: %r", SrcName, Status);
    mX.DoneFiles++;
    return;
  }
  Info = GetFileInfo (Src);
  Size = (Info != NULL) ? Info->FileSize : 0;
  mX.CurSize = Size;
  mX.CurDone = 0;

  StrnCpyS (Final, ARRAY_SIZE (Final), SrcName, ARRAY_SIZE (Final) - 1);
  if (mX.DstFat) {
    SanitizeFatName (Final);
  }
  NeedSplit = (BOOLEAN)(mX.DstFat && Size > FAT_FILE_MAX);
  if (NeedSplit && !mX.Split) {
    ErrorAdd (L"%s: over 4 GiB, FAT cannot hold it (turn on splitting in the menu)", SrcName);
    mX.DoneWork += Size * (mX.Verify ? 2 : 1);
    mX.DoneFiles++;
    goto Out;
  }

  if (NeedSplit) {
    UnicodeSPrint (ConflictName, sizeof (ConflictName), L"%s.001", Final);   // the first part is what would clash
  } else {
    StrnCpyS (ConflictName, ARRAY_SIZE (ConflictName), Final, ARRAY_SIZE (ConflictName) - 1);
  }

  if (SameDir) {
    //
    // Pasting into the folder the file came from: it would "replace" itself (the source is deleted first, the
    // copy then reads nothing). Always take a new name instead.
    //
    UniqueName (DstDir, Final, NeedSplit ? L".001" : L"", PartName, ARRAY_SIZE (PartName));
    StrnCpyS (Final, ARRAY_SIZE (Final), PartName, ARRAY_SIZE (Final) - 1);
  } else if (ExistsIn (DstDir, ConflictName, &IsDir)) {
    CONFLICT  Action = mX.Policy;

    if (IsDir) {
      ErrorAdd (L"%s: a folder with that name exists at the destination", Final);
      mX.DoneWork += Size * (mX.Verify ? 2 : 1);
      mX.DoneFiles++;
      goto Out;
    }
    if (Action == ConflictAsk) {
      CHAR16  Title[MAX_COLS + 4];
      CHAR16  *Items[6];
      INTN    Sel;

      Items[0] = L"Overwrite";
      Items[1] = L"Skip";
      Items[2] = L"Keep both (new name)";
      Items[3] = L"Overwrite all";
      Items[4] = L"Skip all";
      Items[5] = L"Cancel transfer";
      UnicodeSPrint (Title, sizeof (Title), L"Exists: %s", ConflictName);
      Sel = UiMenu (Title, Items, 6, 2);
      UiClear ();
      XferDraw (TRUE);
      switch (Sel) {
        case 0:
          Action = ConflictOverwriteAll;
          break;
        case 1:
          Action = ConflictSkipAll;
          break;
        case 2:
          UniqueName (DstDir, Final, NeedSplit ? L".001" : L"", PartName, ARRAY_SIZE (PartName));
          StrnCpyS (Final, ARRAY_SIZE (Final), PartName, ARRAY_SIZE (Final) - 1);
          Action = (CONFLICT)99;      // handled: new name, no existing file
          break;
        case 3:
          mX.Policy = ConflictOverwriteAll;
          Action = ConflictOverwriteAll;
          break;
        case 4:
          mX.Policy = ConflictSkipAll;
          Action = ConflictSkipAll;
          break;
        default:
          mX.Cancel = TRUE;
          goto Out;
      }
    }
    if (Action == ConflictSkipAll) {
      mX.Skipped++;
      mX.DoneFiles++;
      mX.DoneWork += Size * (mX.Verify ? 2 : 1);
      goto Out;
    }
    if (Action == ConflictOverwriteAll && !NeedSplit) {    // split parts are replaced one by one in XferWritePart
      EFI_FILE_PROTOCOL  *Old = NULL;
      Status = DstDir->Open (DstDir, &Old, (CHAR16 *)Final, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0);
      if (!EFI_ERROR (Status) && Old != NULL) {
        if (LooksLikeSource (Old, Info)) {
          Old->Close (Old);
          ErrorAdd (L"%s: same file on the same volume, not replaced", Final);
          mX.DoneWork += Size * (mX.Verify ? 2 : 1);
          mX.DoneFiles++;
          goto Out;
        }
        Status = Old->Delete (Old);
        if (Status == EFI_WARN_DELETE_FAILURE) {           // a warning, not an EFI_ERROR: e.g. read-only file
          Status = EFI_ACCESS_DENIED;
        }
      }
      if (EFI_ERROR (Status)) {
        ErrorAdd (L"overwrite %s: %r", Final, Status);
        mX.DoneWork += Size * (mX.Verify ? 2 : 1);
        mX.DoneFiles++;
        goto Out;
      }
    }
  }

  if (NeedSplit) {
    Parts = (UINTN)((Size + SPLIT_PART_BYTES - 1) / SPLIT_PART_BYTES);
    mX.SplitFiles++;
  }
  Remaining = Size;
  for (P = 0; P < Parts; P++) {
    UINT64  Written = 0;
    UINT64  Len = NeedSplit ? ((Remaining > SPLIT_PART_BYTES) ? SPLIT_PART_BYTES : Remaining) : MAX_UINT64;

    if (NeedSplit) {
      UnicodeSPrint (PartName, sizeof (PartName), L"%s.%03u", Final, (UINT32)(P + 1));
    } else {
      StrnCpyS (PartName, ARRAY_SIZE (PartName), Final, ARRAY_SIZE (PartName) - 1);
    }
    Status = XferWritePart (Src, DstDir, PartName, Len, Info, &Written);
    if (EFI_ERROR (Status)) {
      if (Status != EFI_ABORTED) {
        mX.DoneWork += (Remaining > Written ? Remaining - Written : 0);
      }
      if (NeedSplit && P > 0) {
        //
        // an incomplete NAME.001..NAME.00n set is worse than nothing: remove the parts that did get written
        //
        UINTN  K;
        for (K = 0; K < P; K++) {
          EFI_FILE_PROTOCOL  *Old = NULL;
          UnicodeSPrint (PartName, sizeof (PartName), L"%s.%03u", Final, (UINT32)(K + 1));
          if (!EFI_ERROR (DstDir->Open (DstDir, &Old, PartName, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0)) &&
              Old != NULL) {
            Old->Delete (Old);
            mX.CopiedBytes -= (mX.CopiedBytes >= SPLIT_PART_BYTES) ? SPLIT_PART_BYTES : mX.CopiedBytes;
          }
        }
        ErrorAdd (L"%s: incomplete split set removed", Final);
      }
      break;
    }
    Remaining = (Remaining > Written) ? Remaining - Written : 0;
  }
  mX.DoneFiles++;

Out:
  if (Info != NULL) {
    FreePool (Info);
  }
  Src->Close (Src);
}

STATIC VOID XferScanDir (EFI_FILE_PROTOCOL *Dir);
STATIC VOID XferCopyDir (EFI_FILE_PROTOCOL *SrcDir, EFI_FILE_PROTOCOL *DstParent, CONST CHAR16 *Name, CONST CHAR16 *Display);

STATIC
VOID
XferScanDirBody (
  EFI_FILE_PROTOCOL  *Dir
  )
{
  UINTN  BufSize = 2048;
  UINT8  *Buf = AllocatePool (BufSize);

  if (Buf == NULL) {
    return;
  }
  for ( ; ;) {
    UINTN          Size = BufSize;
    EFI_STATUS     Status = Dir->Read (Dir, &Size, Buf);
    EFI_FILE_INFO  *I;

    if (Status == EFI_BUFFER_TOO_SMALL) {
      FreePool (Buf);
      BufSize = Size + 256;
      Buf = AllocatePool (BufSize);
      if (Buf == NULL) {
        return;
      }
      continue;
    }
    if (EFI_ERROR (Status) || Size == 0 || mX.Cancel) {
      break;
    }
    I = (EFI_FILE_INFO *)Buf;
    if (StrCmp (I->FileName, L".") == 0 || StrCmp (I->FileName, L"..") == 0) {
      continue;
    }
    if ((I->Attribute & EFI_FILE_DIRECTORY) != 0) {
      EFI_FILE_PROTOCOL  *Sub = NULL;
      if (!EFI_ERROR (Dir->Open (Dir, &Sub, I->FileName, EFI_FILE_MODE_READ, 0)) && Sub != NULL) {
        XferScanDir (Sub);
        Sub->Close (Sub);
      }
    } else {
      mX.TotalBytes += I->FileSize;
      mX.TotalFiles++;
    }
    if (mTicks != mX.LastDrawTick) {
      mX.LastDrawTick = mTicks;
      UiPutLine (2, L" Scanning the selection...", ATTR_NORMAL);
      if (InputPending ()) {
        mX.Cancel = TRUE;
      }
    }
  }
  FreePool (Buf);
}

STATIC
VOID
XferCopyDirBody (
  EFI_FILE_PROTOCOL  *SrcDir,
  EFI_FILE_PROTOCOL  *DstParent,
  CONST CHAR16       *Name,
  CONST CHAR16       *Display
  )
{
  EFI_FILE_PROTOCOL  *Dst = NULL;
  EFI_STATUS         Status;
  UINTN              BufSize = 2048;
  UINT8              *Buf;
  CHAR16             Final[300];
  CHAR16             Alt[320];
  BOOLEAN            IsDir;
  BOOLEAN            SameDir = mX.SameDir;

  mX.SameDir = FALSE;
  StrnCpyS (Final, ARRAY_SIZE (Final), Name, ARRAY_SIZE (Final) - 1);
  if (mX.DstFat) {
    SanitizeFatName (Final);
  }
  if (SameDir) {                     // pasting a folder into its own parent: make "name (1)" instead of merging into itself
    UniqueName (DstParent, Final, L"", Alt, ARRAY_SIZE (Alt));
    StrnCpyS (Final, ARRAY_SIZE (Final), Alt, ARRAY_SIZE (Final) - 1);
  }
  if (ExistsIn (DstParent, Final, &IsDir) && !IsDir) {
    ErrorAdd (L"%s: a file with that name exists at the destination", Final);
    return;
  }
  Status = DstParent->Open (DstParent, &Dst, Final, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE,
                            EFI_FILE_DIRECTORY);
  if (EFI_ERROR (Status) || Dst == NULL) {
    ErrorAdd (L"mkdir %s: %r", Final, Status);
    return;
  }
  Buf = AllocatePool (BufSize);
  if (Buf == NULL) {
    Dst->Close (Dst);
    return;
  }
  for ( ; ;) {
    UINTN          Size = BufSize;
    EFI_FILE_INFO  *I;
    CHAR16         Sub[MAX_PATH_CHARS];

    Status = SrcDir->Read (SrcDir, &Size, Buf);
    if (Status == EFI_BUFFER_TOO_SMALL) {
      FreePool (Buf);
      BufSize = Size + 256;
      Buf = AllocatePool (BufSize);
      if (Buf == NULL) {
        break;
      }
      continue;
    }
    if (EFI_ERROR (Status) || Size == 0 || mX.Cancel) {
      break;
    }
    I = (EFI_FILE_INFO *)Buf;
    if (StrCmp (I->FileName, L".") == 0 || StrCmp (I->FileName, L"..") == 0) {
      continue;
    }
    PathJoin (Sub, ARRAY_SIZE (Sub), Display, I->FileName);
    if ((I->Attribute & EFI_FILE_DIRECTORY) != 0) {
      EFI_FILE_PROTOCOL  *SubDir = NULL;
      if (!EFI_ERROR (SrcDir->Open (SrcDir, &SubDir, I->FileName, EFI_FILE_MODE_READ, 0)) && SubDir != NULL) {
        XferCopyDir (SubDir, Dst, I->FileName, Sub);
        SubDir->Close (SubDir);
      } else {
        ErrorAdd (L"open folder %s", I->FileName);
      }
    } else {
      XferCopyFile (SrcDir, Dst, I->FileName, Sub);
    }
    if (mX.Cancel) {
      break;
    }
  }
  if (Buf != NULL) {
    FreePool (Buf);
  }
  Dst->Flush (Dst);
  Dst->Close (Dst);
}

STATIC
VOID
XferScanDir (
  EFI_FILE_PROTOCOL  *Dir
  )
{
  if (mDepth >= MAX_DEPTH) {
    ErrorAdd (L"folders nested too deep (loop?), skipped");
    return;
  }
  mDepth++;
  XferScanDirBody (Dir);
  mDepth--;
}

STATIC
VOID
XferCopyDir (
  EFI_FILE_PROTOCOL  *SrcDir,
  EFI_FILE_PROTOCOL  *DstParent,
  CONST CHAR16       *Name,
  CONST CHAR16       *Display
  )
{
  if (mDepth >= MAX_DEPTH) {
    mX.SameDir = FALSE;
    ErrorAdd (L"%s: folders nested too deep (loop?), skipped", Display);
    return;
  }
  mDepth++;
  XferCopyDirBody (SrcDir, DstParent, Name, Display);
  mDepth--;
}

/** Run the whole clipboard into DstVol:DstPath. */
STATIC
VOID
XferRun (
  VOLUME        *DstVol,
  CONST CHAR16  *DstPath
  )
{
  EFI_FILE_PROTOCOL  *DstDir = NULL;
  UINTN              I;
  UINTN              Size;
  CHAR16             Line[MAX_COLS + 4];
  CHAR16             *Lines[MAX_ERR + 6];
  UINTN              LineCount = 0;
  CHAR16             S1[24];
  CHAR16             S2[24];
  UINTN              StartTick;
  UINT64             Speed;

  ZeroMem (&mX, sizeof (mX));
  mDepth = 0;
  mX.Verify = mVerify;
  mX.Split  = mSplit;
  mX.DstFat = FsIsFat (DstVol->Kind) || DstVol->Kind == FsUnknown;
  mX.BufSize = COPY_BUF_BYTES;
  while (mX.BufSize >= 16 * 1024 && (mX.Buf = AllocatePool (mX.BufSize)) == NULL) {
    mX.BufSize /= 2;
  }
  if (mX.Buf == NULL) {
    return;
  }
  mTicks = 0;
  UiClear ();
  UiPutLine (0, L" StorageXfer - preparing", ATTR_TITLE);

  if (EFI_ERROR (OpenDirPath (DstVol, DstPath, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, &DstDir)) || DstDir == NULL) {
    Lines[0] = L"Cannot open the destination for writing.";
    UiMessage (L"Copy failed", Lines, 1, ATTR_POPUP);
    FreePool (mX.Buf);
    return;
  }

  //
  // 1. scan folders for the totals
  //
  for (I = 0; I < mClipCount && !mX.Cancel; I++) {
    VOLUME             *SV = NULL;
    EFI_FILE_PROTOCOL  *Par = NULL;
    UINTN              K;

    for (K = 0; K < mVolCount; K++) {
      if (mVols[K].Handle == mClip[I].Volume) {
        SV = &mVols[K];
      }
    }
    if (SV == NULL) {
      continue;
    }
    if (!mClip[I].IsDir) {
      mX.TotalBytes += mClip[I].Size;
      mX.TotalFiles++;
      continue;
    }
    if (!EFI_ERROR (OpenDirPath (SV, mClip[I].Parent, EFI_FILE_MODE_READ, &Par)) && Par != NULL) {
      EFI_FILE_PROTOCOL  *D = NULL;
      if (!EFI_ERROR (Par->Open (Par, &D, mClip[I].Name, EFI_FILE_MODE_READ, 0)) && D != NULL) {
        XferScanDir (D);
        D->Close (D);
      }
      Par->Close (Par);
    }
  }
  mX.TotalWork = mX.TotalBytes * (mX.Verify ? 2 : 1);
  mTicks = 0;
  StartTick = 0;
  UiClear ();
  XferDraw (TRUE);

  //
  // 2. copy
  //
  for (I = 0; I < mClipCount && !mX.Cancel; I++) {
    VOLUME             *SV = NULL;
    EFI_FILE_PROTOCOL  *Par = NULL;
    UINTN              K;
    CHAR16             Disp[MAX_PATH_CHARS];

    for (K = 0; K < mVolCount; K++) {
      if (mVols[K].Handle == mClip[I].Volume) {
        SV = &mVols[K];
      }
    }
    if (SV == NULL) {
      ErrorAdd (L"%s: source volume is gone", mClip[I].Name);
      continue;
    }
    PathJoin (Disp, ARRAY_SIZE (Disp), mClip[I].Parent, mClip[I].Name);
    mX.SrcSameVol = (BOOLEAN)(SV == DstVol);
    mX.SameDir    = (BOOLEAN)(SV == DstVol && PathSame (mClip[I].Parent, DstPath));
    if (EFI_ERROR (OpenDirPath (SV, mClip[I].Parent, EFI_FILE_MODE_READ, &Par)) || Par == NULL) {
      ErrorAdd (L"%s: cannot open the source folder", mClip[I].Parent);
      continue;
    }
    if (mClip[I].IsDir) {
      EFI_FILE_PROTOCOL  *D = NULL;
      if (!EFI_ERROR (Par->Open (Par, &D, mClip[I].Name, EFI_FILE_MODE_READ, 0)) && D != NULL) {
        XferCopyDir (D, DstDir, mClip[I].Name, Disp);
        D->Close (D);
      } else {
        ErrorAdd (L"open folder %s", mClip[I].Name);
      }
    } else {
      XferCopyFile (Par, DstDir, mClip[I].Name, Disp);
    }
    Par->Close (Par);
  }
  DstDir->Flush (DstDir);
  DstDir->Close (DstDir);
  {
    EFI_FILE_PROTOCOL  *R = NULL;
    if (!EFI_ERROR (OpenRoot (DstVol, &R)) && R != NULL) {
      R->Flush (R);
      R->Close (R);
    }
  }
  (VOID)StartTick;

  //
  // 3. summary
  //
  FmtSize (mX.CopiedBytes, S1, ARRAY_SIZE (S1));
  Speed = (mTicks == 0) ? 0 : (mX.DoneWork * 4) / mTicks;
  FmtSize (Speed, S2, ARRAY_SIZE (S2));
  Size = sizeof (Line);
  UnicodeSPrint (Line, Size, L"%s: %u file(s), %s written, %s/s", mX.Cancel ? L"CANCELLED" : L"Done",
                 (UINT32)mX.DoneFiles, S1, S2);
  Lines[LineCount++] = AllocateCopyPool (StrSize (Line), Line);
  UnicodeSPrint (Line, Size, L"skipped %u, failed %u, split %u, verify %s", (UINT32)mX.Skipped, (UINT32)mX.Failed,
                 (UINT32)mX.SplitFiles, mX.Verify ? L"on" : L"off");
  Lines[LineCount++] = AllocateCopyPool (StrSize (Line), Line);
  if (mX.SplitFiles != 0) {
    Lines[LineCount++] = AllocateCopyPool (StrSize (L"Split files: NAME.001, .002 ... (Windows: copy /b a.001+a.002 a)"),
                                           L"Split files: NAME.001, .002 ... (Windows: copy /b a.001+a.002 a)");
  }
  for (I = 0; I < mX.ErrCount && I < 12; I++) {
    Lines[LineCount++] = AllocateCopyPool (StrSize (mX.Err[I]), mX.Err[I]);
  }
  if (mX.ErrCount > 12) {
    UnicodeSPrint (Line, Size, L"... and %u more error(s)", (UINT32)(mX.ErrCount - 12));
    Lines[LineCount++] = AllocateCopyPool (StrSize (Line), Line);
  }
  UiClear ();
  UiMessage (L"Transfer result", Lines, LineCount, (mX.Failed != 0 || mX.Cancel) ? ATTR_ERROR : ATTR_POPUP);
  for (I = 0; I < LineCount; I++) {
    FreePool (Lines[I]);
  }
  FreePool (mX.Buf);
  mX.Buf = NULL;
}

//
// ---------------------------------------------------------------------------------------------------------------
// viewer (text / hex)
// ---------------------------------------------------------------------------------------------------------------
//
STATIC
EFI_STATUS
ReadAt (
  EFI_FILE_PROTOCOL  *F,
  UINT64             Off,
  UINT8              *Buf,
  UINTN              *Len
  )
{
  EFI_STATUS  Status = F->SetPosition (F, Off);

  if (EFI_ERROR (Status)) {
    return Status;
  }
  return F->Read (F, Len, Buf);
}

STATIC
VOID
ViewFile (
  VOLUME        *V,
  CONST CHAR16  *FullPath
  )
{
  EFI_FILE_PROTOCOL  *Root = NULL;
  EFI_FILE_PROTOCOL  *F = NULL;
  EFI_FILE_INFO      *Info;
  UINT64             Size;
  UINT64             Off = 0;
  UINT64             Next = 0;
  UINT64             *Hist;
  UINTN              HistCount = 0;
  BOOLEAN            Hex = FALSE;
  UINT8              *Buf;
  UINTN              BufBytes;
  UINTN              Rows;
  UINTN              Bpr;
  EFI_STATUS         Status;
  UINTN              I;
  XINPUT             In;

  if (EFI_ERROR (OpenRoot (V, &Root)) || Root == NULL) {
    return;
  }
  Status = Root->Open (Root, &F, (CHAR16 *)FullPath, EFI_FILE_MODE_READ, 0);
  Root->Close (Root);
  if (EFI_ERROR (Status) || F == NULL) {
    return;
  }
  Info = GetFileInfo (F);
  Size = (Info != NULL) ? Info->FileSize : 0;
  if (Info != NULL) {
    FreePool (Info);
  }
  Rows     = mRows - 3;
  Bpr      = (mCols >= 78) ? 16 : 8;
  BufBytes = (Rows * (mCols + 2)) + 64;
  Buf      = AllocatePool (BufBytes);
  Hist     = AllocatePool (4096 * sizeof (UINT64));
  if (Buf == NULL || Hist == NULL) {
    F->Close (F);
    if (Buf != NULL) {
      FreePool (Buf);
    }
    if (Hist != NULL) {
      FreePool (Hist);
    }
    return;
  }

  //
  // binary-looking files open in hex mode
  //
  {
    UINTN  N = (Size < 2048) ? (UINTN)Size : 2048;
    if (N != 0 && !EFI_ERROR (ReadAt (F, 0, Buf, &N))) {
      for (I = 0; I < N; I++) {
        if (Buf[I] == 0) {
          Hex = TRUE;
          break;
        }
      }
    }
  }

  UiClear ();
  for ( ; ;) {
    CHAR16        Line[MAX_COLS + 4];
    UINTN         N = Hex ? (Rows * Bpr) : (Rows * (mCols - 1));
    UINTN         Consumed = 0;
    UINTN         Row = 0;
    CHAR16        Title[MAX_COLS + 4];
    CONST CHAR16  *Labels[4];
    CMD           Cmds[4];

    if (Off > Size) {
      Off = Size;
    }
    if (N > Size - Off) {
      N = (UINTN)(Size - Off);
    }
    if (N > BufBytes) {
      N = BufBytes;
    }
    if (N != 0 && EFI_ERROR (ReadAt (F, Off, Buf, &N))) {
      N = 0;
    }

    UnicodeSPrint (Title, sizeof (Title), L" View %s   %llu/%llu bytes  [%s]", FullPath, Off, Size, Hex ? L"hex" : L"text");
    UiPutLine (0, Title, ATTR_TITLE);

    if (Hex) {
      for (Row = 0; Row < Rows; Row++) {
        UINTN  Pos = Row * Bpr;
        UINTN  K;
        UINTN  L;

        if (Pos >= N) {
          UiPutLine (1 + Row, L"", ATTR_NORMAL);
          continue;
        }
        L = UnicodeSPrint (Line, sizeof (Line), L" %08llX: ", Off + Pos);
        for (K = 0; K < Bpr; K++) {
          if (Pos + K < N) {
            L += UnicodeSPrint (Line + L, sizeof (Line) - L * sizeof (CHAR16), L"%02X ", Buf[Pos + K]);
          } else {
            L += UnicodeSPrint (Line + L, sizeof (Line) - L * sizeof (CHAR16), L"   ");
          }
        }
        for (K = 0; K < Bpr && Pos + K < N; K++) {
          UINT8  C = Buf[Pos + K];
          Line[L++] = (C >= 0x20 && C < 0x7F) ? (CHAR16)C : L'.';
        }
        Line[L] = 0;
        UiPutLine (1 + Row, Line, ATTR_NORMAL);
      }
      Consumed = Rows * Bpr;
      if (Consumed > N) {
        Consumed = N;
      }
    } else {
      UINTN  Col = 0;
      UINTN  Pos = 0;

      Row = 0;
      Line[0] = 0;
      while (Row < Rows && Pos < N) {
        UINT8  C = Buf[Pos++];

        if (C == '\r') {
          continue;
        }
        if (C == '\n' || Col >= mCols - 2) {
          Line[Col] = 0;
          UiPutLine (1 + Row, Line, ATTR_NORMAL);
          Row++;
          Col = 0;
          Line[0] = 0;
          Consumed = Pos;
          if (C == '\n') {
            continue;
          }
          if (Row >= Rows) {          // page is full: this character belongs to the next page, don't consume it
            Consumed = Pos - 1;
            break;
          }
        }
        if (C == '\t') {
          UINTN  Stop = (Col + 8) & ~7U;
          while (Col < Stop && Col < mCols - 2) {
            Line[Col++] = L' ';
          }
        } else {
          Line[Col++] = (C >= 0x20 && C < 0x7F) ? (CHAR16)C : L'.';
        }
        Consumed = Pos;
      }
      if (Row < Rows && Col != 0) {
        Line[Col] = 0;
        UiPutLine (1 + Row, Line, ATTR_NORMAL);
        Row++;
      }
      for ( ; Row < Rows; Row++) {
        UiPutLine (1 + Row, L"", ATTR_NORMAL);
      }
    }
    Next = Off + Consumed;

    Labels[0] = L"PgUp";    Cmds[0] = CmdPageUp;
    Labels[1] = L"PgDn";    Cmds[1] = CmdPageDown;
    Labels[2] = Hex ? L"Text" : L"Hex";   Cmds[2] = CmdToggleMode;
    Labels[3] = L"Close";   Cmds[3] = CmdBack;
    UiPutLine (mRows - 2, L" Up/Down: page (hex: line)  PgUp/PgDn  H: hex/text  Enter/Esc: close", ATTR_NORMAL);
    UiButtons (mRows - 1, Labels, Cmds, 4);

    WaitInput (&In, 0);
    {
      CMD  C = CmdNone;

      if (In.Kind == XInKey) {
        if (In.Scan == SCAN_UP) {
          C = Hex ? CmdHome : CmdPageUp;          // hex: one line up (handled below)
          if (Hex) {
            Off = (Off > Bpr) ? Off - Bpr : 0;
            C = CmdNone;
          }
        } else if (In.Scan == SCAN_DOWN) {
          if (Hex) {
            if (Off + Bpr < Size) {
              Off += Bpr;
            }
          } else {
            C = CmdPageDown;
          }
        } else if (In.Scan == SCAN_PAGE_UP) {
          C = CmdPageUp;
        } else if (In.Scan == SCAN_PAGE_DOWN || In.Ch == L' ') {
          C = CmdPageDown;
        } else if (In.Scan == SCAN_HOME) {
          Off = 0;
          HistCount = 0;
        } else if (In.Ch == L'h' || In.Ch == L'H') {
          C = CmdToggleMode;
        } else if (In.Ch == CHAR_CARRIAGE_RETURN || In.Scan == SCAN_ESC || In.Ch == L'q' || In.Ch == L'Q' ||
                   In.Ch == CHAR_BACKSPACE) {
          C = CmdBack;
        }
      } else if (In.Kind == XInTouch) {
        if (In.Row == mRows - 1) {
          C = UiButtonHit (In.Col);
        } else {
          C = (In.Row < mRows / 2) ? CmdPageUp : CmdPageDown;
        }
      }
      if (C == CmdBack) {
        break;
      }
      if (C == CmdToggleMode) {
        Hex = !Hex;
        HistCount = 0;
        UiClear ();
      } else if (C == CmdPageDown) {
        if (Next < Size && Next > Off) {
          if (HistCount < 4096) {
            Hist[HistCount++] = Off;
          } else {
            CopyMem (Hist, Hist + 1, 4095 * sizeof (UINT64));
            Hist[4095] = Off;
          }
          Off = Next;
        }
      } else if (C == CmdPageUp) {
        if (Hex) {
          UINT64  Page = (UINT64)Rows * Bpr;
          Off = (Off > Page) ? Off - Page : 0;
        } else if (HistCount > 0) {
          Off = Hist[--HistCount];
        } else {
          Off = 0;
        }
      }
    }
  }
  FreePool (Buf);
  FreePool (Hist);
  F->Close (F);
  UiClear ();
}

//
// ---------------------------------------------------------------------------------------------------------------
// file actions
// ---------------------------------------------------------------------------------------------------------------
//
STATIC
VOID
ShowInfo (
  VOLUME        *V,
  CONST CHAR16  *Path,
  CONST DIRENT  *E
  )
{
  CHAR16  *L[8];
  CHAR16  Tmp[MAX_COLS + 4];
  CHAR16  Sz[24];
  UINTN   N = 0;
  UINTN   I;

  UnicodeSPrint (Tmp, sizeof (Tmp), L"Name : %s", E->Name);
  L[N++] = AllocateCopyPool (StrSize (Tmp), Tmp);
  UnicodeSPrint (Tmp, sizeof (Tmp), L"Path : %s (%s %s)", Path, V->Bus, mFsName[V->Kind]);
  L[N++] = AllocateCopyPool (StrSize (Tmp), Tmp);
  FmtSize (E->Size, Sz, ARRAY_SIZE (Sz));
  UnicodeSPrint (Tmp, sizeof (Tmp), L"Size : %s (%llu bytes)", E->IsDir ? L"folder" : Sz, E->Size);
  L[N++] = AllocateCopyPool (StrSize (Tmp), Tmp);
  UnicodeSPrint (Tmp, sizeof (Tmp), L"Time : %04u-%02u-%02u %02u:%02u:%02u", E->Mod.Year, E->Mod.Month, E->Mod.Day,
                 E->Mod.Hour, E->Mod.Minute, E->Mod.Second);
  L[N++] = AllocateCopyPool (StrSize (Tmp), Tmp);
  UnicodeSPrint (Tmp, sizeof (Tmp), L"Attr : 0x%llX%s%s%s", E->Attribute, (E->Attribute & EFI_FILE_READ_ONLY) ? L" ReadOnly" : L"",
                 (E->Attribute & EFI_FILE_HIDDEN) ? L" Hidden" : L"", (E->Attribute & EFI_FILE_SYSTEM) ? L" System" : L"");
  L[N++] = AllocateCopyPool (StrSize (Tmp), Tmp);
  UiMessage (L"Info", L, N, ATTR_POPUP);
  for (I = 0; I < N; I++) {
    FreePool (L[I]);
  }
}

STATIC
VOID
ShowCrc (
  VOLUME        *V,
  CONST CHAR16  *FullPath,
  UINT64        Size
  )
{
  EFI_FILE_PROTOCOL  *Root = NULL;
  EFI_FILE_PROTOCOL  *F = NULL;
  UINT32             Crc = 0;
  EFI_STATUS         Status;
  CHAR16             Tmp[MAX_COLS + 4];
  CHAR16             *L[2];

  ZeroMem (&mX, sizeof (mX));
  mDepth = 0;
  mX.BufSize = COPY_BUF_BYTES;
  while (mX.BufSize >= 16 * 1024 && (mX.Buf = AllocatePool (mX.BufSize)) == NULL) {
    mX.BufSize /= 2;
  }
  if (mX.Buf == NULL || EFI_ERROR (OpenRoot (V, &Root)) || Root == NULL) {
    return;
  }
  Status = Root->Open (Root, &F, (CHAR16 *)FullPath, EFI_FILE_MODE_READ, 0);
  Root->Close (Root);
  if (EFI_ERROR (Status) || F == NULL) {
    FreePool (mX.Buf);
    return;
  }
  mTicks = 0;
  mX.TotalWork = Size;
  StrnCpyS (mX.Cur, ARRAY_SIZE (mX.Cur), FullPath, ARRAY_SIZE (mX.Cur) - 1);
  mX.CurSize = Size;
  UiClear ();
  XferDraw (TRUE);
  Status = ReadWholeFileCrc (F, Size, &Crc, TRUE);
  F->Close (F);
  FreePool (mX.Buf);
  mX.Buf = NULL;
  if (Status == EFI_ABORTED) {
    UnicodeSPrint (Tmp, sizeof (Tmp), L"Cancelled");
  } else if (EFI_ERROR (Status)) {
    UnicodeSPrint (Tmp, sizeof (Tmp), L"Read error: %r", Status);
  } else {
    UnicodeSPrint (Tmp, sizeof (Tmp), L"CRC32 = %08X", Crc);
  }
  L[0] = Tmp;
  UiClear ();
  UiMessage (L"Checksum", L, 1, ATTR_POPUP);
}

STATIC
VOID
RunEfi (
  VOLUME        *V,
  CONST CHAR16  *FullPath
  )
{
  EFI_DEVICE_PATH_PROTOCOL  *Dp;
  EFI_HANDLE                Image = NULL;
  EFI_STATUS                Status;
  UINTN                     ExitSize = 0;
  CHAR16                    *Exit = NULL;

  Dp = FileDevicePath (V->Handle, FullPath);
  if (Dp == NULL) {
    return;
  }
  Status = gBS->LoadImage (FALSE, gImageHandle, Dp, NULL, 0, &Image);
  FreePool (Dp);
  if (!EFI_ERROR (Status)) {
    gST->ConOut->SetAttribute (gST->ConOut, ATTR_NORMAL);
    gST->ConOut->ClearScreen (gST->ConOut);
    gST->ConOut->EnableCursor (gST->ConOut, TRUE);
    Status = gBS->StartImage (Image, &ExitSize, &Exit);
    if (Exit != NULL) {
      FreePool (Exit);
    }
  }
  UiInit ();
  UiClear ();
  if (EFI_ERROR (Status)) {
    CHAR16  Tmp[MAX_COLS + 4];
    CHAR16  *L[1];
    UnicodeSPrint (Tmp, sizeof (Tmp), L"Image ended with: %r", Status);
    L[0] = Tmp;
    UiMessage (L"Run", L, 1, ATTR_POPUP);
    UiClear ();
  }
}

STATIC
VOID
MakeFolder (
  VOLUME        *V,
  CONST CHAR16  *Path
  )
{
  CHAR16             Name[100];
  CHAR16             Auto[110];
  EFI_FILE_PROTOCOL  *Dir = NULL;
  EFI_FILE_PROTOCOL  *New = NULL;
  EFI_STATUS         Status;
  BOOLEAN            IsDir;
  UINTN              N;
  CHAR16             Tmp[MAX_COLS + 4];
  CHAR16             *L[1];

  if (V->ReadOnly) {
    L[0] = L"This volume is read-only.";
    UiMessage (L"New folder", L, 1, ATTR_ERROR);
    return;
  }
  Status = OpenDirPath (V, Path, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, &Dir);
  if (EFI_ERROR (Status) || Dir == NULL) {
    UnicodeSPrint (Tmp, sizeof (Tmp), L"Cannot open the folder: %r", Status);
    L[0] = Tmp;
    UiMessage (L"New folder", L, 1, ATTR_ERROR);
    return;
  }
  StrCpyS (Name, ARRAY_SIZE (Name), L"NewFolder");
  for (N = 1; ExistsIn (Dir, Name, &IsDir) && N < 1000; N++) {
    UnicodeSPrint (Name, sizeof (Name), L"NewFolder (%u)", (UINT32)N);
  }
  StrCpyS (Auto, ARRAY_SIZE (Auto), Name);
  if (!UiReadLine (L"Folder name:", Name, ARRAY_SIZE (Name))) {
    Dir->Close (Dir);
    return;
  }
  if (FsIsFat (V->Kind)) {
    SanitizeFatName (Name);
  }
  Status = Dir->Open (Dir, &New, Name, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, EFI_FILE_DIRECTORY);
  if (!EFI_ERROR (Status) && New != NULL) {
    New->Close (New);
    Dir->Flush (Dir);
  } else {
    UnicodeSPrint (Tmp, sizeof (Tmp), L"Cannot create '%s': %r", Name, Status);
    L[0] = Tmp;
    UiMessage (L"New folder", L, 1, ATTR_ERROR);
  }
  Dir->Close (Dir);
}

//
// ---------------------------------------------------------------------------------------------------------------
// browser
// ---------------------------------------------------------------------------------------------------------------
//
STATIC
VOID
ShowHelp (
  VOID
  )
{
  CHAR16  *L[12];

  L[0]  = L"Switch buttons: Vol+ = Up, Vol- = Down, Power = Enter";
  L[1]  = L"Enter on a folder opens it; on a file it opens an action menu";
  L[2]  = L"First entry '..' goes up; Menu has copy/paste/new folder/volumes/...";
  L[3]  = L"Keys: Space mark  A all  U none  C copy  P paste  V view  I info";
  L[4]  = L"      M menu  Tab volumes  R rescan  N new folder  Bksp up  Q quit";
  L[5]  = L"Touch: tap a row to select, tap again to open; tap [ ] to mark;";
  L[6]  = L"       tap the buttons on the bottom row";
  L[7]  = L"Copy = mark items, Copy, go to the destination FAT volume/folder, Paste.";
  L[8]  = L"NTFS/exFAT/ext4/XFS/Btrfs/F2FS volumes are read-only sources; FAT is writable.";
  L[9]  = L"Files over 4 GiB are split to NAME.001, NAME.002 ... on FAT (menu toggle).";
  UiMessage (L"StorageXfer help", L, 10, ATTR_POPUP);
}

STATIC
VOID
ClipFromBrowser (
  VOLUME        *V,
  CONST CHAR16  *Path,
  UINTN         Cursor
  )
{
  UINTN  Marked = 0;
  UINTN  I;
  UINTN  K = 0;

  for (I = 0; I < mEntCount; I++) {
    if (mEnt[I].Marked) {
      Marked++;
    }
  }
  if (Marked == 0 && Cursor >= 1 && Cursor <= mEntCount) {
    mEnt[Cursor - 1].Marked = TRUE;
    Marked = 1;
  }
  ClipClear ();
  if (Marked == 0) {
    return;
  }
  mClip = AllocateZeroPool (Marked * sizeof (CLIP_ITEM));
  if (mClip == NULL) {
    return;
  }
  for (I = 0; I < mEntCount; I++) {
    if (!mEnt[I].Marked) {
      continue;
    }
    mClip[K].Volume = V->Handle;
    mClip[K].Parent = AllocateCopyPool (StrSize (Path), Path);
    mClip[K].Name   = AllocateCopyPool (StrSize (mEnt[I].Name), mEnt[I].Name);
    mClip[K].IsDir  = mEnt[I].IsDir;
    mClip[K].Size   = mEnt[I].Size;
    if (!mEnt[I].IsDir) {
      mClipBytes += mEnt[I].Size;
    }
    K++;
  }
  mClipCount = K;
}

STATIC
VOID
DoPaste (
  VOLUME        *V,
  CONST CHAR16  *Path
  )
{
  CHAR16  Tmp[MAX_COLS + 4];
  CHAR16  *L[1];
  CHAR16  *Items[2];
  UINTN   I;
  INTN    Sel;

  if (mClipCount == 0) {
    L[0] = L"Nothing to paste. Mark items and use Copy first.";
    UiMessage (L"Paste", L, 1, ATTR_ERROR);
    return;
  }
  if (V->ReadOnly) {
    UnicodeSPrint (Tmp, sizeof (Tmp), L"%s volumes are read-only here. Paste into a FAT volume (SD / FAT32 USB).",
                   mFsName[V->Kind]);
    L[0] = Tmp;
    UiMessage (L"Paste", L, 1, ATTR_ERROR);
    return;
  }
  //
  // refuse to copy a folder into itself
  //
  for (I = 0; I < mClipCount; I++) {
    if (mClip[I].IsDir && mClip[I].Volume == V->Handle) {
      CHAR16  Full[MAX_PATH_CHARS];
      PathJoin (Full, ARRAY_SIZE (Full), mClip[I].Parent, mClip[I].Name);
      if (PathIsInside (Path, Full)) {
        L[0] = L"The destination is inside a folder being copied.";
        UiMessage (L"Paste", L, 1, ATTR_ERROR);
        return;
      }
    }
  }
  UnicodeSPrint (Tmp, sizeof (Tmp), L"Paste %u item(s) into %s %s ?", (UINT32)mClipCount, V->Label[0] ? V->Label : V->Bus, Path);
  Items[0] = L"Yes, copy";
  Items[1] = L"No";
  Sel = UiMenu (Tmp, Items, 2, 0);
  if (Sel != 0) {
    return;
  }
  XferRun (V, Path);
}

STATIC
INTN
BrowserRun (
  UINTN  VolIndex
  )
{
  VOLUME   *V = &mVols[VolIndex];
  CHAR16   Path[MAX_PATH_CHARS];
  UINTN    Cursor = 0;
  UINTN    Top = 0;
  BOOLEAN  Reload = TRUE;
  CHAR16   Msg[MAX_COLS + 4];
  CHAR16   PrevName[300];
  XINPUT   In;

  StrCpyS (Path, ARRAY_SIZE (Path), L"\\");
  PrevName[0] = 0;
  Msg[0] = 0;
  UiClear ();

  for ( ; ;) {
    UINTN         ListFirst = 3;
    UINTN         ListRows = mRows - 3 - 3;
    UINTN         ViewCount;
    UINTN         I;
    UINTN         MarkedCount = 0;
    UINT64        MarkedBytes = 0;
    CHAR16        Line[MAX_COLS + 4];
    CHAR16        Tmp[64];
    CONST CHAR16  *Labels[7];
    CMD           Cmds[7];
    CMD           C = CmdNone;

    if (Reload) {
      EFI_STATUS  St = DirLoad (V, Path);
      if (EFI_ERROR (St)) {
        UnicodeSPrint (Msg, sizeof (Msg), L"Cannot read this folder: %r", St);
      }
      Cursor = 0;
      Top    = 0;
      if (PrevName[0] != 0) {
        for (I = 0; I < mEntCount; I++) {
          if (StriCmp (mEnt[I].Name, PrevName) == 0) {
            Cursor = I + 1;
            break;
          }
        }
        PrevName[0] = 0;
      }
      Reload = FALSE;
      UiClear ();
    }
    ViewCount = mEntCount + 1;
    if (Cursor >= ViewCount) {
      Cursor = ViewCount - 1;
    }
    if (Cursor < Top) {
      Top = Cursor;
    }
    if (Cursor >= Top + ListRows) {
      Top = Cursor - ListRows + 1;
    }
    for (I = 0; I < mEntCount; I++) {
      if (mEnt[I].Marked) {
        MarkedCount++;
        if (!mEnt[I].IsDir) {
          MarkedBytes += mEnt[I].Size;
        }
      }
    }

    UnicodeSPrint (Line, sizeof (Line), L" StorageXfer %s   %s %s %s %s", APP_VERSION, V->Bus, mFsName[V->Kind],
                   V->ReadOnly ? L"(read-only)" : L"(writable)", V->Label);
    UiPutLine (0, Line, ATTR_TITLE);
    UnicodeSPrint (Line, sizeof (Line), L" %s", Path);
    UiPutLine (1, Line, ATTR_NORMAL);
    UiPutLine (2, L"     Name                                         Size        Modified", ATTR_HEADER);

    for (I = 0; I < ListRows; I++) {
      UINTN   Index = Top + I;
      UINTN   Attr = ATTR_NORMAL;
      CHAR16  Sz[24];

      if (Index >= ViewCount) {
        UiPutLine (ListFirst + I, L"", ATTR_NORMAL);
        continue;
      }
      if (Index == 0) {
        UnicodeSPrint (Line, sizeof (Line), L"     [..]  %s", (StrCmp (Path, L"\\") == 0) ? L"(volume list)" : L"(up)");
        Attr = ATTR_DIR;
      } else {
        DIRENT  *E = &mEnt[Index - 1];
        UINTN   NameW = (mCols > 56) ? mCols - 1 - 38 : 12;
        CHAR16  Nm[300];

        StrnCpyS (Nm, ARRAY_SIZE (Nm), E->Name, ARRAY_SIZE (Nm) - 1);
        if (StrLen (Nm) > NameW && NameW > 3) {
          Nm[NameW - 2] = L'~';
          Nm[NameW - 1] = 0;
        }
        if (E->IsDir) {
          UnicodeSPrint (Sz, sizeof (Sz), L"<DIR>");
        } else {
          FmtSize (E->Size, Sz, ARRAY_SIZE (Sz));
        }
        UnicodeSPrint (Line, sizeof (Line), L" %s  %-*s %10s  %04u-%02u-%02u %02u:%02u", E->Marked ? L"[x]" : L"[ ]", (UINTN)NameW,
                       Nm, Sz, E->Mod.Year, E->Mod.Month, E->Mod.Day, E->Mod.Hour, E->Mod.Minute);
        Attr = E->IsDir ? ATTR_DIR : ATTR_NORMAL;
        if (E->Marked) {
          Attr = ATTR_MARK;
        }
      }
      if (Index == Cursor) {
        Attr = ATTR_CURSOR;
      }
      UiPutLine (ListFirst + I, Line, Attr);
    }

    FmtSize (MarkedBytes, Tmp, ARRAY_SIZE (Tmp));
    {
      CHAR16  Clip[MAX_COLS + 4];
      ClipLine (Clip, ARRAY_SIZE (Clip));
      UnicodeSPrint (Line, sizeof (Line), L" Marked %u (%s)   %s   verify %s, split %s", (UINT32)MarkedCount, Tmp, Clip,
                     mVerify ? L"on" : L"off", mSplit ? L"on" : L"off");
    }
    UiPutLine (mRows - 3, Line, ATTR_NORMAL);
    UiPutLine (mRows - 2, Msg, (Msg[0] != 0) ? ATTR_ERROR : ATTR_NORMAL);
    Labels[0] = L"Menu";   Cmds[0] = CmdMenu;
    Labels[1] = L"Mark";   Cmds[1] = CmdMark;
    Labels[2] = L"Copy";   Cmds[2] = CmdCopy;
    Labels[3] = L"Paste";  Cmds[3] = CmdPaste;
    Labels[4] = L"PgUp";   Cmds[4] = CmdPageUp;
    Labels[5] = L"PgDn";   Cmds[5] = CmdPageDown;
    Labels[6] = L"Vols";   Cmds[6] = CmdVolumes;
    UiButtons (mRows - 1, Labels, Cmds, 7);

    Msg[0] = 0;
    WaitInput (&In, 0);

    if (In.Kind == XInKey) {
      switch (In.Scan) {
        case SCAN_UP:        C = CmdUp;       break;
        case SCAN_DOWN:      C = CmdDown;     break;
        case SCAN_PAGE_UP:   C = CmdPageUp;   break;
        case SCAN_PAGE_DOWN: C = CmdPageDown; break;
        case SCAN_HOME:      C = CmdHome;     break;
        case SCAN_END:       C = CmdEnd;      break;
        case SCAN_LEFT:      C = CmdBack;     break;
        case SCAN_RIGHT:     C = CmdEnter;    break;
        case SCAN_ESC:       C = CmdBack;     break;
        case SCAN_F1:        C = CmdHelp;     break;
        default:
          switch (In.Ch) {
            case CHAR_CARRIAGE_RETURN: C = CmdEnter; break;
            case CHAR_BACKSPACE:       C = CmdBack; break;
            case CHAR_TAB:             C = CmdVolumes; break;
            case L' ':                 C = CmdMark; break;
            case L'a': case L'A':      C = CmdMarkAll; break;
            case L'u': case L'U':      C = CmdClearMarks; break;
            case L'c': case L'C':      C = CmdCopy; break;
            case L'p': case L'P':      C = CmdPaste; break;
            case L'v': case L'V':      C = CmdView; break;
            case L'i': case L'I':      C = CmdInfo; break;
            case L'm': case L'M':      C = CmdMenu; break;
            case L'r': case L'R':      C = CmdRescan; break;
            case L'n': case L'N':      C = CmdMkdir; break;
            case L'q': case L'Q':      C = CmdQuit; break;
            case L'?':                 C = CmdHelp; break;
            default: break;
          }
          break;
      }
    } else if (In.Kind == XInTouch) {
      if (In.Row == mRows - 1) {
        C = UiButtonHit (In.Col);
      } else if (In.Row >= ListFirst && In.Row < ListFirst + ListRows) {
        UINTN  Index = Top + In.Row - ListFirst;
        if (Index < ViewCount) {
          if (In.Col < 6 && Index != 0) {
            Cursor = Index;
            C = CmdMark;
            if (Cursor > 0) {
              Cursor--;           // CmdMark advances; stay on the tapped row
            }
            Cursor = Index;
            mEnt[Index - 1].Marked = !mEnt[Index - 1].Marked;
            C = CmdNone;
          } else if (Index == Cursor) {
            C = CmdEnter;
          } else {
            Cursor = Index;
          }
        }
      }
    }

    switch (C) {
      case CmdUp:
        Cursor = (Cursor == 0) ? ViewCount - 1 : Cursor - 1;
        break;
      case CmdDown:
        Cursor = (Cursor + 1) % ViewCount;
        break;
      case CmdPageUp:
        Cursor = (Cursor > ListRows) ? Cursor - ListRows : 0;
        break;
      case CmdPageDown:
        Cursor = (Cursor + ListRows < ViewCount) ? Cursor + ListRows : ViewCount - 1;
        break;
      case CmdHome:
        Cursor = 0;
        break;
      case CmdEnd:
        Cursor = ViewCount - 1;
        break;
      case CmdMark:
        if (Cursor >= 1) {
          mEnt[Cursor - 1].Marked = !mEnt[Cursor - 1].Marked;
        }
        Cursor = (Cursor + 1 < ViewCount) ? Cursor + 1 : Cursor;
        break;
      case CmdMarkAll:
        for (I = 0; I < mEntCount; I++) {
          mEnt[I].Marked = TRUE;
        }
        break;
      case CmdClearMarks:
        for (I = 0; I < mEntCount; I++) {
          mEnt[I].Marked = FALSE;
        }
        break;
      case CmdCopy:
        ClipFromBrowser (V, Path, Cursor);
        UnicodeSPrint (Msg, sizeof (Msg), L"%u item(s) copied to the clipboard. Open the destination (FAT) folder and Paste.",
                       (UINT32)mClipCount);
        Msg[0] = Msg[0];
        break;
      case CmdPaste:
        DoPaste (V, Path);
        Reload = TRUE;
        UiClear ();
        break;
      case CmdBack:
        if (StrCmp (Path, L"\\") == 0) {
          DirFree ();
          return 0;
        }
        {
          UINTN  L = StrLen (Path);
          UINTN  S = L;
          while (S > 0 && Path[S - 1] != L'\\') {
            S--;
          }
          StrnCpyS (PrevName, ARRAY_SIZE (PrevName), Path + S, ARRAY_SIZE (PrevName) - 1);
        }
        PathParent (Path);
        Reload = TRUE;
        break;
      case CmdVolumes:
        DirFree ();
        return 0;
      case CmdQuit:
        DirFree ();
        return 1;
      case CmdHelp:
        ShowHelp ();
        UiClear ();
        break;
      case CmdRescan:
        ConnectAll ();
        DirFree ();
        return 2;
      case CmdMkdir:
        MakeFolder (V, Path);
        Reload = TRUE;
        UiClear ();
        break;
      case CmdInfo:
        if (Cursor >= 1) {
          CHAR16  Full[MAX_PATH_CHARS];
          PathJoin (Full, ARRAY_SIZE (Full), Path, mEnt[Cursor - 1].Name);
          ShowInfo (V, Full, &mEnt[Cursor - 1]);
          UiClear ();
        }
        break;
      case CmdView:
        if (Cursor >= 1 && !mEnt[Cursor - 1].IsDir) {
          CHAR16  Full[MAX_PATH_CHARS];
          PathJoin (Full, ARRAY_SIZE (Full), Path, mEnt[Cursor - 1].Name);
          ViewFile (V, Full);
        }
        break;
      case CmdMenu:
      {
        CHAR16  *Items[12];
        CHAR16  Item[12][60];
        INTN    Sel;
        UINTN   N = 0;

        StrCpyS (Item[N], 60, L"Copy marked (or current) to clipboard"); Items[N] = Item[N]; N++;
        StrCpyS (Item[N], 60, L"Paste here");                            Items[N] = Item[N]; N++;
        StrCpyS (Item[N], 60, L"Mark all");                              Items[N] = Item[N]; N++;
        StrCpyS (Item[N], 60, L"Clear marks");                           Items[N] = Item[N]; N++;
        StrCpyS (Item[N], 60, L"New folder here");                       Items[N] = Item[N]; N++;
        StrCpyS (Item[N], 60, L"Volume list");                           Items[N] = Item[N]; N++;
        StrCpyS (Item[N], 60, L"Rescan devices");                        Items[N] = Item[N]; N++;
        UnicodeSPrint (Item[N], 60 * sizeof (CHAR16), L"Verify after copy: %s", mVerify ? L"ON" : L"OFF"); Items[N] = Item[N]; N++;
        UnicodeSPrint (Item[N], 60 * sizeof (CHAR16), L"Split files > 4 GiB on FAT: %s", mSplit ? L"ON" : L"OFF"); Items[N] = Item[N]; N++;
        StrCpyS (Item[N], 60, L"Help");                                  Items[N] = Item[N]; N++;
        StrCpyS (Item[N], 60, L"Quit StorageXfer");                      Items[N] = Item[N]; N++;
        Sel = UiMenu (L"Menu", Items, N, 0);
        UiClear ();
        switch (Sel) {
          case 0:
            ClipFromBrowser (V, Path, Cursor);
            UnicodeSPrint (Msg, sizeof (Msg), L"%u item(s) copied to the clipboard. Open the destination (FAT) folder and Paste.",
                           (UINT32)mClipCount);
            break;
          case 1:
            DoPaste (V, Path);
            Reload = TRUE;
            UiClear ();
            break;
          case 2:
            for (I = 0; I < mEntCount; I++) {
              mEnt[I].Marked = TRUE;
            }
            break;
          case 3:
            for (I = 0; I < mEntCount; I++) {
              mEnt[I].Marked = FALSE;
            }
            break;
          case 4:
            MakeFolder (V, Path);
            Reload = TRUE;
            UiClear ();
            break;
          case 5:
            DirFree ();
            return 0;
          case 6:
            ConnectAll ();
            DirFree ();
            return 2;
          case 7:
            mVerify = !mVerify;
            break;
          case 8:
            mSplit = !mSplit;
            break;
          case 9:
            ShowHelp ();
            UiClear ();
            break;
          case 10:
            DirFree ();
            return 1;
          default:
            break;
        }
        break;
      }
      case CmdEnter:
        if (Cursor == 0) {
          if (StrCmp (Path, L"\\") == 0) {
            DirFree ();
            return 0;
          }
          {
            UINTN  L = StrLen (Path);
            UINTN  S = L;
            while (S > 0 && Path[S - 1] != L'\\') {
              S--;
            }
            StrnCpyS (PrevName, ARRAY_SIZE (PrevName), Path + S, ARRAY_SIZE (PrevName) - 1);
          }
          PathParent (Path);
          Reload = TRUE;
        } else if (mEnt[Cursor - 1].IsDir) {
          CHAR16  Next[MAX_PATH_CHARS];
          PathJoin (Next, ARRAY_SIZE (Next), Path, mEnt[Cursor - 1].Name);
          StrCpyS (Path, ARRAY_SIZE (Path), Next);
          Reload = TRUE;
        } else {
          CHAR16  Full[MAX_PATH_CHARS];
          CHAR16  *Items[6];
          CHAR16  Mk[40];
          UINTN   N = 0;
          INTN    Sel;
          BOOLEAN IsEfi;
          UINTN   Len = StrLen (mEnt[Cursor - 1].Name);

          PathJoin (Full, ARRAY_SIZE (Full), Path, mEnt[Cursor - 1].Name);
          IsEfi = (BOOLEAN)(Len > 4 && StriCmp (mEnt[Cursor - 1].Name + Len - 4, L".efi") == 0);
          UnicodeSPrint (Mk, sizeof (Mk), L"%s", mEnt[Cursor - 1].Marked ? L"Unmark" : L"Mark");
          Items[N++] = Mk;
          Items[N++] = L"View (text / hex)";
          Items[N++] = L"Info";
          Items[N++] = L"CRC32 checksum";
          Items[N++] = L"Copy this file to clipboard";
          if (IsEfi) {
            Items[N++] = L"Run this .efi";
          }
          Sel = UiMenu (mEnt[Cursor - 1].Name, Items, N, 1);
          UiClear ();
          switch (Sel) {
            case 0:
              mEnt[Cursor - 1].Marked = !mEnt[Cursor - 1].Marked;
              break;
            case 1:
              ViewFile (V, Full);
              break;
            case 2:
              ShowInfo (V, Full, &mEnt[Cursor - 1]);
              UiClear ();
              break;
            case 3:
              ShowCrc (V, Full, mEnt[Cursor - 1].Size);
              UiClear ();
              break;
            case 4:
              for (I = 0; I < mEntCount; I++) {
                mEnt[I].Marked = FALSE;
              }
              mEnt[Cursor - 1].Marked = TRUE;
              ClipFromBrowser (V, Path, Cursor);
              UnicodeSPrint (Msg, sizeof (Msg), L"Copied to the clipboard. Open the destination (FAT) folder and Paste.");
              break;
            case 5:
              {
                CHAR16  *Yn[2];
                Yn[0] = L"Run";
                Yn[1] = L"Cancel";
                if (UiMenu (L"Run this image?", Yn, 2, 1) == 0) {
                  RunEfi (V, Full);
                }
                UiClear ();
              }
              break;
            default:
              break;
          }
        }
        break;
      default:
        break;
    }
  }
}

//
// ---------------------------------------------------------------------------------------------------------------
// volume list
// ---------------------------------------------------------------------------------------------------------------
//
STATIC
VOID
ShowVolumeInfo (
  VOLUME  *V
  )
{
  CHAR16  *L[6];
  CHAR16  Tmp[MAX_COLS + 4];
  CHAR16  A[24];
  CHAR16  B[24];
  UINTN   N = 0;
  UINTN   I;

  UnicodeSPrint (Tmp, sizeof (Tmp), L"Label : %s", V->Label[0] ? V->Label : L"(none)");
  L[N++] = AllocateCopyPool (StrSize (Tmp), Tmp);
  UnicodeSPrint (Tmp, sizeof (Tmp), L"Bus   : %s     File system: %s", V->Bus, mFsName[V->Kind]);
  L[N++] = AllocateCopyPool (StrSize (Tmp), Tmp);
  FmtSize (V->Size, A, ARRAY_SIZE (A));
  FmtSize (V->Free, B, ARRAY_SIZE (B));
  UnicodeSPrint (Tmp, sizeof (Tmp), L"Size  : %s    Free: %s", V->HaveInfo ? A : L"?", V->HaveInfo ? B : L"?");
  L[N++] = AllocateCopyPool (StrSize (Tmp), Tmp);
  UnicodeSPrint (Tmp, sizeof (Tmp), L"Block : %u bytes   Access: %s", V->BlockSize, V->ReadOnly ? L"read-only" : L"read/write");
  L[N++] = AllocateCopyPool (StrSize (Tmp), Tmp);
  UiMessage (L"Volume", L, N, ATTR_POPUP);
  for (I = 0; I < N; I++) {
    FreePool (L[I]);
  }
}

STATIC
INTN
VolumesRun (
  VOID
  )
{
  UINTN   Cursor = 0;
  UINTN   Top = 0;
  XINPUT  In;

  UiClear ();
  for ( ; ;) {
    UINTN         ListFirst = 3;
    UINTN         ListRows = mRows - 3 - 3;
    UINTN         I;
    CHAR16        Line[MAX_COLS + 4];
    CONST CHAR16  *Labels[4];
    CMD           Cmds[4];
    CMD           C = CmdNone;

    if (mVolCount != 0 && Cursor >= mVolCount) {
      Cursor = mVolCount - 1;
    }
    if (Cursor < Top) {
      Top = Cursor;
    }
    if (Cursor >= Top + ListRows) {
      Top = Cursor - ListRows + 1;
    }
    UnicodeSPrint (Line, sizeof (Line), L" StorageXfer %s - volumes", APP_VERSION);
    UiPutLine (0, Line, ATTR_TITLE);
    UiPutLine (1, L" Pick a volume to browse (SD card, USB drives, ...)", ATTR_NORMAL);
    UiPutLine (2, L" No Bus    FS       RW        Size        Free  Label", ATTR_HEADER);
    for (I = 0; I < ListRows; I++) {
      UINTN  Index = Top + I;
      if (Index < mVolCount) {
        VolumeLine (Index, &mVols[Index], Line, ARRAY_SIZE (Line));
        UiPutLine (ListFirst + I, Line, (Index == Cursor) ? ATTR_CURSOR : (mVols[Index].ReadOnly ? ATTR_NORMAL : ATTR_GOOD));
      } else {
        UiPutLine (ListFirst + I, (mVolCount == 0 && I == 0) ? L" No volumes found. Plug in a drive and use Rescan." : L"",
                   ATTR_NORMAL);
      }
    }
    ClipLine (Line, ARRAY_SIZE (Line));
    UiPutLine (mRows - 3, Line, ATTR_NORMAL);
    UiPutLine (mRows - 2, L" Green = writable (FAT). White = read-only source (NTFS, exFAT, ext4, ...).", ATTR_NORMAL);
    Labels[0] = L"Open";   Cmds[0] = CmdEnter;
    Labels[1] = L"Rescan"; Cmds[1] = CmdRescan;
    Labels[2] = L"Info";   Cmds[2] = CmdInfo;
    Labels[3] = L"Quit";   Cmds[3] = CmdQuit;
    UiButtons (mRows - 1, Labels, Cmds, 4);

    WaitInput (&In, 0);
    if (In.Kind == XInKey) {
      switch (In.Scan) {
        case SCAN_UP:    C = CmdUp;    break;
        case SCAN_DOWN:  C = CmdDown;  break;
        case SCAN_ESC:   C = CmdQuit;  break;
        case SCAN_RIGHT: C = CmdEnter; break;
        case SCAN_F1:    C = CmdHelp;  break;
        default:
          switch (In.Ch) {
            case CHAR_CARRIAGE_RETURN: C = CmdEnter; break;
            case L'r': case L'R':      C = CmdRescan; break;
            case L'i': case L'I':      C = CmdInfo; break;
            case L'q': case L'Q':      C = CmdQuit; break;
            case L'?':                 C = CmdHelp; break;
            default: break;
          }
          break;
      }
    } else if (In.Kind == XInTouch) {
      if (In.Row == mRows - 1) {
        C = UiButtonHit (In.Col);
      } else if (In.Row >= ListFirst && In.Row < ListFirst + ListRows && Top + In.Row - ListFirst < mVolCount) {
        UINTN  Index = Top + In.Row - ListFirst;
        if (Index == Cursor) {
          C = CmdEnter;
        } else {
          Cursor = Index;
        }
      }
    }
    switch (C) {
      case CmdUp:
        if (mVolCount != 0) {
          Cursor = (Cursor == 0) ? mVolCount - 1 : Cursor - 1;
        }
        break;
      case CmdDown:
        if (mVolCount != 0) {
          Cursor = (Cursor + 1) % mVolCount;
        }
        break;
      case CmdEnter:
        if (mVolCount != 0) {
          return (INTN)Cursor;
        }
        break;
      case CmdInfo:
        if (mVolCount != 0) {
          ShowVolumeInfo (&mVols[Cursor]);
          UiClear ();
        }
        break;
      case CmdRescan:
        return -2;
      case CmdHelp:
        ShowHelp ();
        UiClear ();
        break;
      case CmdQuit:
        return -1;
      default:
        break;
    }
  }
}

//
// ---------------------------------------------------------------------------------------------------------------
// entry
// ---------------------------------------------------------------------------------------------------------------
//
EFI_STATUS
EFIAPI
StorageXferMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;

  CrcInit ();
  UiInit ();
  InputInit ();
  gBS->SetWatchdogTimer (0, 0, 0, NULL);          // a long copy must not trip the firmware watchdog
  Status = gBS->CreateEvent (EVT_TIMER | EVT_NOTIFY_SIGNAL, TPL_CALLBACK, TickNotify, NULL, &mTickEvent);
  if (!EFI_ERROR (Status)) {
    gBS->SetTimer (mTickEvent, TimerPeriodic, 2500000);   // 250 ms
  }

  VolumesLoad ();
  for ( ; ;) {
    INTN  Sel = VolumesRun ();

    if (Sel == -1) {
      break;
    }
    if (Sel == -2) {
      UiClear ();
      UiPutLine (2, L" Rescanning devices...", ATTR_NORMAL);
      ClipClear ();
      ConnectAll ();
      VolumesLoad ();
      continue;
    }
    for ( ; ;) {
      INTN  R = BrowserRun ((UINTN)Sel);
      if (R == 2) {
        ClipClear ();
        VolumesLoad ();
        Sel = -2;
        break;
      }
      if (R == 1) {
        Sel = -1;
      }
      break;
    }
    if (Sel == -1) {
      break;
    }
    if (Sel == -2) {
      continue;
    }
    UiClear ();
  }

  if (mTickEvent != NULL) {
    gBS->SetTimer (mTickEvent, TimerCancel, 0);
    gBS->CloseEvent (mTickEvent);
  }
  ClipClear ();
  DirFree ();
  VolumesFree ();
  gST->ConOut->SetAttribute (gST->ConOut, ATTR_NORMAL);
  gST->ConOut->ClearScreen (gST->ConOut);
  gST->ConOut->EnableCursor (gST->ConOut, TRUE);
  return EFI_SUCCESS;
}
