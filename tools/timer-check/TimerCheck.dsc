## @file
#  Platform description that only builds TimerCheck.efi (AArch64). Not part of the bl33 build.
#
#  build -a AARCH64 -t GCC -b RELEASE -p TimerCheck.dsc               # TimerLib = SwitchArchTimerLib
#  build -a AARCH64 -t GCC -b RELEASE -p TimerCheck.dsc -D STOCK_TIMERLIB=1   # TimerLib = edk2 ArmArchTimerLib
#  (PACKAGES_PATH must contain the edk2 tree and the directory that holds NintendoSwitchPkg)
##

[Defines]
  PLATFORM_NAME                  = TimerCheck
  PLATFORM_GUID                  = a40d1f4f-3535-4b8b-ac22-d83f2aa0cacf
  PLATFORM_VERSION               = 0.1
  DSC_SPECIFICATION              = 0x00010005
  OUTPUT_DIRECTORY               = Build/TimerCheck
  SUPPORTED_ARCHITECTURES        = AARCH64
  BUILD_TARGETS                  = DEBUG|RELEASE
  SKUID_IDENTIFIER               = DEFAULT

!include MdePkg/MdeLibs.dsc.inc

[LibraryClasses]
  UefiApplicationEntryPoint|MdePkg/Library/UefiApplicationEntryPoint/UefiApplicationEntryPoint.inf
  UefiBootServicesTableLib|MdePkg/Library/UefiBootServicesTableLib/UefiBootServicesTableLib.inf
  UefiRuntimeServicesTableLib|MdePkg/Library/UefiRuntimeServicesTableLib/UefiRuntimeServicesTableLib.inf
  UefiLib|MdePkg/Library/UefiLib/UefiLib.inf
  DevicePathLib|MdePkg/Library/UefiDevicePathLib/UefiDevicePathLib.inf
  MemoryAllocationLib|MdePkg/Library/UefiMemoryAllocationLib/UefiMemoryAllocationLib.inf
  BaseLib|MdePkg/Library/BaseLib/BaseLib.inf
  BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
  PrintLib|MdePkg/Library/BasePrintLib/BasePrintLib.inf
  PcdLib|MdePkg/Library/BasePcdLibNull/BasePcdLibNull.inf
  DebugLib|MdePkg/Library/BaseDebugLibNull/BaseDebugLibNull.inf
  RegisterFilterLib|MdePkg/Library/RegisterFilterLibNull/RegisterFilterLibNull.inf
  CompilerIntrinsicsLib|MdePkg/Library/CompilerIntrinsicsLib/CompilerIntrinsicsLib.inf
  ArmLib|MdePkg/Library/ArmLib/ArmBaseLib.inf
  ArmMmuLib|UefiCpuPkg/Library/ArmMmuLib/ArmMmuBaseLib.inf
  ArmSmcLib|MdePkg/Library/ArmSmcLib/ArmSmcLib.inf
  ArmHvcLib|ArmPkg/Library/ArmHvcLib/ArmHvcLib.inf
  ArmGenericTimerCounterLib|ArmPkg/Library/ArmGenericTimerPhyCounterLib/ArmGenericTimerPhyCounterLib.inf
!ifdef STOCK_TIMERLIB
  TimerLib|ArmPkg/Library/ArmArchTimerLib/ArmArchTimerLib.inf
!else
  TimerLib|NintendoSwitchPkg/Library/SwitchArchTimerLib/SwitchArchTimerLib.inf
!endif

[Components]
  TimerCheckPkg/TimerCheck.inf
