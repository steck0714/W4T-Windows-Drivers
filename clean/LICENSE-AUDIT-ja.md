# bl33.bin にコンパイルされる NintendoSwitchPkg 内ファイルの著作権表示

`tools/license_audit.py` の出力（ビルドした 139 ファイル。EDK2 本体は含まない）。
見出し部分の文字列による仕分けで、法的判断ではない。

## NVIDIA の著作権表示あり: 11

- `Drivers/ClockManagementDxe/clock.c`
- `Drivers/PinMuxDxe/Tegra210/pinmux.c`
- `Drivers/PinMuxDxe/pinmux-common.c`
- `Drivers/SdMmcDxe/Include/SdMmc.h`
- `Include/Device/Max77620.h`
- `Include/Device/NvAddressMap.h`
- `Include/Device/PinMux.h`
- `Include/Device/Pmc.h`
- `Include/Protocol/Utc/Tegra210/PinMux.h`
- `Include/Protocol/Utc/TegraUsb.h`
- `Library/NintendoSwitchPlatformLib/SwitchMem.c`

## NVIDIA 表示なし / GPL（hekate 移植・U-Boot など）: 40

- `Drivers/ClockManagementDxe/Tegra210/clock.c`
- `Drivers/EhciPciEmulationDxe/PciEmulation.c`
- `Drivers/PinMuxDxe/Tegra210/Gpio.h`
- `Drivers/SdMmcDxe/SdMmc.c`
- `Drivers/SdMmcDxe/SdMmcSoc.h`
- `Drivers/TouchPanelDxe/TouchPanel.c`
- `Include/Device/MemoryMap.h`
- `Include/Device/T210.h`
- `Include/Foundation/Types.h`
- `Include/Library/ClockLib.h`
- `Include/Library/EarlyTimerLib.h`
- `Include/Library/GpioLib.h`
- `Include/Library/I2cLib.h`
- `Include/Library/Max7762xLib.h`
- `Include/Library/PinmuxLib.h`
- `Include/Library/Utc/BounceBuf.h`
- `Include/Protocol/TegraUsbFallback.h`
- `Include/Protocol/Utc/ClkRst.h`
- `Include/Protocol/Utc/Clock.h`
- `Include/Protocol/Utc/Ehci.h`
- `Include/Protocol/Utc/Gpio.h`
- `Include/Protocol/Utc/Mmc.h`
- `Include/Protocol/Utc/PinMux.h`
- `Include/Protocol/Utc/Pmc.h`
- `Include/Protocol/Utc/Tegra.h`
- `Include/Protocol/Utc/Tegra210/Clock-Tables.h`
- `Include/Protocol/Utc/Tegra210/Clock.h`
- `Include/Protocol/Utc/Tegra210/Sysctl.h`
- `Include/Protocol/Utc/Tegra210/Tegra.h`
- `Include/Protocol/Utc/UBootBlk.h`
- `Include/Protocol/Utc/Usb.h`
- `Include/Protocol/WinXJoyConInput.h`
- `Include/Shim/MemAlign.h`
- `Library/ClockLib/ClockLib.c`
- `Library/EarlyTimerLib/EarlyTimerLib.c`
- `Library/GpioLib/GpioLib.c`
- `Library/I2cLib/I2cLib.c`
- `Library/Max7762xPmicLib/Max7762xPmicLib.c`
- `Library/PlatformBootManagerLib/GpuHandoff.c`
- `Library/PlatformBootManagerLib/LiteGpuPowerCheck.c`

## 許諾が緩いもの（BSD 等）: 51

- `AcpiTables/Facs.aslc`
- `AcpiTables/Gtdt.aslc`
- `AcpiTables/Madt.aslc`
- `AcpiTables/Platform.h`
- `Drivers/EhciDxeTegra/ComponentName.c`
- `Drivers/EhciDxeTegra/ComponentName.h`
- `Drivers/EhciDxeTegra/Ehci.c`
- `Drivers/EhciDxeTegra/Ehci.h`
- `Drivers/EhciDxeTegra/EhciDebug.c`
- `Drivers/EhciDxeTegra/EhciDebug.h`
- `Drivers/EhciDxeTegra/EhciReg.c`
- `Drivers/EhciDxeTegra/EhciReg.h`
- `Drivers/EhciDxeTegra/EhciSched.c`
- `Drivers/EhciDxeTegra/EhciSched.h`
- `Drivers/EhciDxeTegra/EhciUrb.c`
- `Drivers/EhciDxeTegra/EhciUrb.h`
- `Drivers/EhciDxeTegra/UsbHcMem.c`
- `Drivers/EhciDxeTegra/UsbHcMem.h`
- `Drivers/MouseCursorDxe/MouseCursorDxe.c`
- `Drivers/MouseCursorDxe/SwitchMouseCursor.h`
- `Drivers/SidebandButtonDxe/SidebandButtons.c`
- `Drivers/SidebandButtonDxe/SwitchSidebandButtons.h`
- `Drivers/SmBiosTableDxe/ReleaseInfo.h`
- `Drivers/SmBiosTableDxe/SmBiosTableDxe.c`
- `Drivers/WinxRemapDxe/WinxRemapDxe.c`
- `Library/BaseDebugLibSerialPort/DebugLib.c`
- `Library/MemoryInitPeiLib/MemoryInitPeiLib.c`
- `Library/NintendoSwitchPlatformLib/ArmPlatformHelper.S`
- `Library/NintendoSwitchPlatformLib/Switch.c`
- `Library/PlatformBootManagerLib/LiteHomeBoot.c`
- `Library/PlatformBootManagerLib/PlatformBm.c`
- `Library/PlatformBootManagerLib/PlatformBm.h`
- `Library/PlatformBootManagerLib/SwitchBootEntries.c`
- `Library/PlatformBootManagerLib/SwitchBootEntries.h`
- `Library/PlatformBootManagerLib/SwitchBootMenu.c`
- `Library/PlatformBootManagerLib/SwitchBootMenu.h`
- `Library/PlatformBootManagerLib/SwitchScreenshot.c`
- `Library/PlatformBootManagerLib/SwitchScreenshot.h`
- `Library/PlatformBootManagerLib/SwitchVisuals.c`
- `Library/PlatformBootManagerLib/SwitchVisuals.h`
- `Library/PlatformBootManagerLib/WifiPrepareBoot.c`
- `Library/SwitchArchTimerLib/SwitchArchTimerLib.c`
- `Library/VirtualRealTimeClockLib/VirtualRealTimeClockLib.c`
- `LiteSdTest/LiteSdTest.c`
- `Platforms/Switch/SwitchBoardDetect.h`
- `PrePi/AArch64/ArchPrePi.c`
- `PrePi/AArch64/ArmPlatformStackLib.S`
- `PrePi/AArch64/ModuleEntryPoint.S`
- `PrePi/MainUniCore.c`
- `PrePi/PrePi.c`
- `PrePi/PrePi.h`

## ファイル内に表示なし（リポジトリ全体の GPL-2.0 扱い）: 37

- `AcpiTables/Dbg2.aslc`
- `AcpiTables/Fadt.aslc`
- `AcpiTables/Pptt.aslc`
- `Drivers/ClockManagementDxe/ClockManagement.c`
- `Drivers/ClockManagementDxe/Include/UBootClkImpl.h`
- `Drivers/ClockManagementDxe/UBootClockManagement.c`
- `Drivers/EhciPciEmulationDxe/TegraUsb.h`
- `Drivers/PinMuxDxe/Gpio.c`
- `Drivers/PinMuxDxe/Include/Gpio.h`
- `Drivers/PinMuxDxe/PinMux.c`
- `Drivers/PmicDxe/Pmic.c`
- `Drivers/SdMmcDxe/EfiBlkDeviceOp.c`
- `Drivers/SdMmcDxe/Include/EfiProto.h`
- `Drivers/SdMmcDxe/Include/HostOp.h`
- `Drivers/SdMmcDxe/Include/TegraMmc.h`
- `Drivers/SdMmcDxe/MmcHostOp.c`
- `Drivers/SimpleFbDxe/SimpleFbDxe.c`
- `Drivers/TouchPanelDxe/Fts4.h`
- `Include/Device/StaticDevices.h`
- `Include/Device/TouchPanel.h`
- `Include/FwReleaseInfo.h`
- `Include/Library/SdMmc.h`
- `Include/Protocol/ClockManagement.h`
- `Include/Protocol/PinMux.h`
- `Include/Protocol/Pmic.h`
- `Include/Protocol/UBootClockManagement.h`
- `Include/Protocol/Utc/ErrNo.h`
- `Include/Shim/BitOps.h`
- `Include/Shim/DebugLib.h`
- `Include/Shim/Kernel.h`
- `Include/Shim/TimerLib.h`
- `Include/Shim/UBootIo.h`
- `Library/ClockLib/ClockLibPrivate.h`
- `Library/DmaBounceBufferLib/BounceBuf.c`
- `OperatingSystems/Windows/Acpi/SwitchExtensions.asl`
- `Platforms/Switch/t214/Hoag/Acpi/Sio.asl`
- `Platforms/Switch/t214/Hoag/Acpi/Windows.asl`

