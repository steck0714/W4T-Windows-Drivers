/** @file
  TimerCheck - UEFI Shell application that checks TimerLib against the architectural counter.

  Built twice by run-qemu.sh: once with NintendoSwitchPkg's SwitchArchTimerLib (fixed 19.2 MHz) and once with
  edk2's stock ArmArchTimerLib (reads CNTFRQ_EL0). It is meant to be run in a UEFI Shell, in QEMU or on the console.

  What it checks (all through the public TimerLib API, so it tests whatever TimerLib it was linked with):
    1. GetPerformanceCounterProperties() / GetTimeInNanoSecond() agree with an independent integer reference.
    2. MicroSecondDelay() / NanoSecondDelay() never return early, and do not overshoot grossly, measured in raw
       counter ticks (CNTPCT_EL0), not in wall-clock time.

  It also prints CNTFRQ_EL0 and CurrentEL. On the console, CNTFRQ_EL0 = 0 (or anything other than 19200000) means
  TimerDxe, the RTC libraries and SmBiosTableDxe (all of which read CNTFRQ_EL0 and not the fixed value) disagree
  with SwitchArchTimerLib. That line is informational; only the PASS/FAIL checks decide the exit status.

  The last line is "RESULT: PASS" or "RESULT: FAIL (n)". Nothing is written anywhere and the machine is not reset.
**/

#include <Uefi.h>
#include <Library/UefiLib.h>
#include <Library/BaseLib.h>
#include <Library/ArmLib.h>
#include <Library/ArmGenericTimerCounterLib.h>
#include <Library/TimerLib.h>

STATIC UINTN  mFail = 0;
STATIC UINTN  mPass = 0;

STATIC
VOID
Check (
  IN BOOLEAN      Ok,
  IN CONST CHAR8  *Name,
  IN UINT64       A,
  IN UINT64       B
  )
{
  if (Ok) {
    mPass++;
    Print (L"  [PASS] %a\n", Name);
  } else {
    mFail++;
    Print (L"  [FAIL] %a  (got %lu, expected %lu)\n", Name, A, B);
  }
}

STATIC
UINT64
ReadCurrentEl (
  VOID
  )
{
  UINT64  V;

  __asm__ volatile ("mrs %0, CurrentEL" : "=r" (V));
  return (V >> 2) & 3;
}

EFI_STATUS
EFIAPI
UefiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  UINT64  Freq;
  UINT64  CntFrq;
  UINT64  T;
  UINT64  Expect;
  UINT64  C0;
  UINT64  C1;
  UINT64  D;
  UINT64  Need;
  UINTN   I;

  STATIC CONST UINT64  TickCases[]  = { 0, 1, 2, 3, 19200000, 19200001, 38400000, 123456789, 1000000000, 10000000000ULL };
  STATIC CONST UINTN   UsCases[]    = { 1, 7, 100, 1000, 20000, 100000 };
  STATIC CONST UINTN   NsCases[]    = { 1, 100, 1000, 100000 };

  Print (L"TimerCheck\n");

  CntFrq = ArmReadCntFrq ();
  Freq   = GetPerformanceCounterProperties (NULL, NULL);
  Print (L"  CurrentEL            : EL%lu\n", ReadCurrentEl ());
  Print (L"  CNTFRQ_EL0           : %lu Hz\n", CntFrq);
  Print (L"  TimerLib frequency   : %lu Hz\n", Freq);
  if (Freq != CntFrq) {
    Print (L"  NOTE: TimerLib frequency != CNTFRQ_EL0. TimerDxe/RTC/SMBIOS use CNTFRQ_EL0.\n");
    Print (L"        Expected on QEMU with SwitchArchTimerLib; on a Switch it should NOT happen.\n");
  }

  Check (Freq != 0, "TimerLib frequency is nonzero", Freq, 1);

  Print (L"GetTimeInNanoSecond:\n");
  for (I = 0; I < ARRAY_SIZE (TickCases); I++) {
    T      = TickCases[I];
    Expect = DivU64x64Remainder (MultU64x64 (T, 1000000000ULL), Freq, NULL);
    Check (GetTimeInNanoSecond (T) == Expect, "ticks -> ns equals floor(ticks*1e9/Freq)", GetTimeInNanoSecond (T), Expect);
  }

  Print (L"MicroSecondDelay (counter ticks):\n");
  for (I = 0; I < ARRAY_SIZE (UsCases); I++) {
    Need = DivU64x64Remainder (MultU64x64 (UsCases[I], Freq) + 999999, 1000000, NULL);
    C0   = ArmGenericTimerGetSystemCount ();
    MicroSecondDelay (UsCases[I]);
    C1 = ArmGenericTimerGetSystemCount ();
    D  = C1 - C0;
    Print (L"    %lu us: %lu ticks (need >= %lu)", (UINT64)UsCases[I], D, Need);
    if (CntFrq != 0) {
      Print (L", real %lu ns", DivU64x64Remainder (MultU64x64 (D, 1000000000ULL), CntFrq, NULL));
    }

    Print (L"\n");
    Check (D >= Need, "never returns early", D, Need);
    Check (D <= Need * 2 + MultU64x64 (CntFrq != 0 ? CntFrq : Freq, 1) / 5000, "does not overshoot grossly", D, Need * 2);
  }

  Print (L"NanoSecondDelay (counter ticks):\n");
  for (I = 0; I < ARRAY_SIZE (NsCases); I++) {
    Need = DivU64x64Remainder (MultU64x64 (NsCases[I], Freq) + 999999999, 1000000000, NULL);
    C0   = ArmGenericTimerGetSystemCount ();
    NanoSecondDelay (NsCases[I]);
    C1 = ArmGenericTimerGetSystemCount ();
    D  = C1 - C0;
    Print (L"    %lu ns: %lu ticks (need >= %lu)\n", (UINT64)NsCases[I], D, Need);
    Check (D >= Need, "never returns early", D, Need);
  }

  if (mFail == 0) {
    Print (L"RESULT: PASS (%lu checks)\n", (UINT64)mPass);
  } else {
    Print (L"RESULT: FAIL (%lu)\n", (UINT64)mFail);
  }

  return mFail == 0 ? EFI_SUCCESS : EFI_ABORTED;
}
