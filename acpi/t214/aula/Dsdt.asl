/** @file
  Differentiated System Description Table Fields (DSDT)

  Copyright (c) 2014-2018, ARM Ltd. All rights reserved.<BR>
  Copyright (c) 2019-2020, Bingxing Wang. All rights reserved.<BR>
  Portion retrieved from Surface RT 2 DSDT dump

  This program and the accompanying materials are licensed and made available under 
  the terms and conditions of the BSD License which accompanies this distribution.  
  The full text of the license may be found at
  http://opensource.org/licenses/bsd-license.php

  THE PROGRAM IS DISTRIBUTED UNDER THE BSD LICENSE ON AN "AS IS" BASIS,
  WITHOUT WARRANTIES OR REPRESENTATIONS OF ANY KIND, EITHER EXPRESS OR IMPLIED.

**/

#include "Platform.h"

DefinitionBlock("DsdtTable.aml", "DSDT", 1, "NVIDIA", "TEGRA210", EFI_ACPI_ARM_OEM_REVISION) 
{
    Scope(_SB) 
    {

        Device(CPU0) 
        {
            Name(_HID, "ACPI0007")
            Name(_UID, 0)
        }

        Device(CPU1) 
        {
            Name(_HID, "ACPI0007")
            Name(_UID, 1)
        }

        Device(CPU2) 
        {
            Name(_HID, "ACPI0007")
            Name(_UID, 2)
        }

        Device(CPU3) 
        {
            Name(_HID, "ACPI0007")
            Name(_UID, 3)
        }

        // Helper functions
        Method (GCRS, 3, NotSerialized)
        {
            Name (RSRC, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite,
                    0x00000000,         // Address Base
                    0x00000000,         // Address Length
                    _Y00)
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, _Y01)
                {
                    0x00000000,
                }
            })
            CreateDWordField (RSRC, \_SB.GCRS._Y00._BAS, MBAS)  // _BAS: Base Address
            CreateDWordField (RSRC, \_SB.GCRS._Y00._LEN, MBLE)  // _LEN: Length
            CreateWordField (RSRC, \_SB.GCRS._Y01._INT, INTN)  // _INT: Interrupts
            MBAS = Arg0
            MBLE = Arg1
            INTN = Arg2
            Return (RSRC)
        }

        Method (CRSD, 2, NotSerialized)
        {
            Name (RSRC, ResourceTemplate ()
            {
                FixedDMA (0x0000, 0x0000, Width32bit, _Y07)
                FixedDMA (0x0001, 0x0001, Width32bit, _Y08)
            })
            CreateWordField (RSRC, One, REQ1)
            CreateWordField (RSRC, \_SB.CRSD._Y07._TYP, CHN1)  // _TYP: Type
            CreateWordField (RSRC, \_SB.CRSD._Y08._DMA, REQ2)  // _DMA: Direct Memory Access
            CreateWordField (RSRC, \_SB.CRSD._Y08._TYP, CHN2)  // _TYP: Type
            REQ1 = Arg0
            REQ2 = (Arg0 | 0x20)
            CHN1 = Arg1
            CHN2 = Arg1++
            Return (RSRC)
        }

        Method (CRS3, 5, NotSerialized)
        {
            Local0 = GCRS (Arg0, Arg1, Arg2)
            Local1 = CRSD (Arg3, Arg4)
            Return (ConcatenateResTemplate (Local0, Local1))
        }

        // UART 2: Right Joy-Con
        Device (UAR2)
        {
            Method (_HID, 0, NotSerialized)
            {
                Return ("NVDA0100")
            }

            Name (_UID, One)
            Method (_CRS, 0, NotSerialized)
            {
                Return (CRS3 (0x70006040, 0x40, 0x45, 0x09, 0x02))
            }

            Method (_STA, 0, NotSerialized)
            {
                // AArch64: UART B is not clocked; Windows ARM64 has an inbox driver for NVDA0100
                // and touching it raised an SError. Hidden from the OS.
                Return (Zero)
            }
        }

        // SDMMC1: microSD slot. Only this controller is described to Windows.
        Device (SDC1)
        {
            Name (_HID, "PNP0D40")
            Name (_UID, Zero)
            // Tegra SDMMC DMA does not snoop the CPU caches. Without _CCA = 0 Windows ARM64
            // treats the device as coherent, skips cache maintenance, and ADMA reads stale descriptors.
            Name (_CCA, Zero)
            Method (_CRS, 0, NotSerialized)
            {
                Return (GCRS (0x700B0000, 0x200, 0x2E))
            }

            Method (_STA, 0, NotSerialized)
            {
                Return (0x0F)
            }

            Device (SDMM)
            {
                Name (_ADR, Zero)
                Method (_RMV, 0, NotSerialized)
                {
                    Return (Zero)
                }
            }
        }

        // Touch panel, read by our HID minidriver over I2C3.
        Device (TCH1)
        {
            Name (_HID, "SWTS0001")
            Name (_UID, Zero)
            Method (_STA, 0, NotSerialized)
            {
                Return (0x0F)
            }
        }

        // BCM4356 Wi-Fi on Tegra PCIe root port 1, prepared by UEFI (WifiProbe in SdMmc.c, Windows 11 builds). The
        // resources are the contract of the SwitchWifi driver (winx project, tegra_resources.h):
        // PCIe host/AFI registers, the endpoint configuration window, the outbound memory
        // aperture and the legacy INTx (GIC SPI 98). Present only when UEFI left the PCIe
        // controller running (AFI/PEX clocks on, PEX/AFI/PCIEX resets released).
        Device (WFI0)
        {
            Name (_HID, "SWOA0D01")
            Name (_UID, Zero)
            Name (_CCA, Zero)
            OperationRegion (WCAR, SystemMemory, 0x60006000, 0x320)
            Field (WCAR, DWordAcc, NoLock, Preserve)
            {
                Offset (0x0C),
                RSTU, 32,
                Offset (0x18),
                ENBU, 32,
                Offset (0x310),
                RSTS, 32
            }

            Method (_STA, 0, Serialized)
            {
                If (((RSTU & 0x540) == Zero) && ((ENBU & 0x140) == 0x140))
                {
                    Return (0x0F)
                }
                Return (Zero)
            }

            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x01000000, 0x00004000)
                Memory32Fixed (ReadWrite, 0x02000000, 0x00001000)
                Memory32Fixed (ReadWrite, 0x13000000, 0x0D000000)
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 0x82 }
            })

            // Last-resort isolation used by the driver: Arg0 = 1 holds PEX, AFI and PCIEX in
            // reset through the clock and reset controller. Returns 1 when that is confirmed.
            Method (WIRS, 1, Serialized)
            {
                If (Arg0 == One)
                {
                    RSTS = 0x540
                    If ((RSTU & 0x540) != 0x540)
                    {
                        Return (Zero)
                    }
                }
                Return (One)
            }
        }

        // BCM4356A3 Bluetooth on UART-D (GIC SPI 90 = GSI 122, level high), H4 transport for the
        // SwitchBluetooth driver (winx project). Prepared by BtPrepare in SdMmc.c; present only
        // when UEFI left UART-D clocked and out of reset.
        Device (BTH0)
        {
            Name (_HID, "SWOA0B01")
            Name (_UID, Zero)
            OperationRegion (BCAR, SystemMemory, 0x60006000, 0x20)
            Field (BCAR, DWordAcc, NoLock, Preserve)
            {
                Offset (0x0C),
                BRSU, 32,
                Offset (0x18),
                BENU, 32
            }

            Method (_STA, 0, Serialized)
            {
                If (((BRSU & 0x02) == Zero) && ((BENU & 0x02) == 0x02))
                {
                    Return (0x0F)
                }
                Return (Zero)
            }

            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x70006300, 0x00000040)
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 0x7A }
            })
        }

        // Speaker for the SwitchAudio driver (winx project): AHUB (ADMAIF, XBAR, I2S1) and ADMA.
        // Prepared by AudioPrepare in SdMmc.c; present only when the d_audio clock runs. No
        // I2cSerialBus to the codec (there is no Windows I2C1 driver), so the driver does not
        // follow the jack after boot: UEFI picks speaker or headphones at boot.
        Device (AUD0)
        {
            Name (_HID, "SWOA0C01")
            Name (_UID, Zero)
            OperationRegion (ACAR, SystemMemory, 0x60006000, 0x400)
            Field (ACAR, DWordAcc, NoLock, Preserve)
            {
                Offset (0x358),
                ARSV, 32,
                Offset (0x360),
                AENV, 32
            }

            Method (_STA, 0, Serialized)
            {
                If (((ARSV & 0x400) == Zero) && ((AENV & 0x400) == 0x400))
                {
                    Return (0x0F)
                }
                Return (Zero)
            }

            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x702D0000, 0x00002000)
                Memory32Fixed (ReadWrite, 0x702E2000, 0x00001000)
            })
        }


        // XUSB host for the inbox USBXHCI (PNP0D10), prepared by XusbPrepare in SdMmc.c (Windows 11
        // builds) when the Falcon firmware is on the FAT partition. Layout as in winx and
        // hayato41200/Windows-for-Switch, which verified it on hardware: _CCA = 0 (the xHCI DMA is
        // not cache-coherent), host registers and SPI 39. Present only when the host is out of
        // reset: XusbPrepare puts it back into reset on any failure.
        Device (XHC0)
        {
            Name (_HID, "PNP0D10")
            Name (_CID, "PNP0D10")
            Name (_UID, Zero)
            Name (_CCA, Zero)

            OperationRegion (XCAR, SystemMemory, 0x60006000, 0x20)
            Field (XCAR, DWordAcc, NoLock, Preserve)
            {
                Offset (0x0C),
                XRST, 32,
                Offset (0x18),
                XENB, 32
            }

            Method (_STA, 0, Serialized)
            {
                If (((XRST & 0x02000000) == Zero) && ((XENB & 0x02000000) == 0x02000000))
                {
                    Return (0x0F)
                }
                Return (Zero)
            }

            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x70090000, 0x00008000)
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 0x47 }
            })
        }

        // Falcon mailbox (SPI 40, lane-5 LFPS), for the winx tegraxusb driver (SWOA0D02).
        Device (XFW0)
        {
            Name (_HID, "SWOA0D02")
            Name (_UID, Zero)
            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x70098000, 0x00001000)
                Memory32Fixed (ReadWrite, 0x7009F5A0, 0x00000004)
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 0x48 }
            })
            Method (_STA, 0, NotSerialized)
            {
                Return (\_SB.XHC0._STA ())
            }
        }


        // GM20B GPU for the experimental mesa-switch-woa render driver (test builds, GPUTEST=1):
        // the resources of its platform/t214_resources.h (T214_GPU_*), render only: no POST
        // framebuffer and no display controller (those stay with the firmware framebuffer). The
        // driver requires the LIC window (its SWITCH_LITE_GPU_IRQ resource) and routes the
        // nonstall interrupt itself. The GPU stays in reset and clamped; the driver powers it
        // through swbatt.
        Device (GPU0)
        {
            Name (_HID, "SWOA0F01")
            Name (_UID, Zero)
            Name (_CLS, Package () { 0x03, 0x02, Zero })
            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x57000000, 0x01000000)   // registers
                Memory32Fixed (ReadWrite, 0x58000000, 0x01000000)   // BAR1
                Memory32Fixed (ReadWrite, 0x538F0000, 0x00001000)   // aux
                Memory32Fixed (ReadWrite, 0x60006280, 0x00000018)   // CAR GPU clock/reset
                Memory32Fixed (ReadWrite, 0x6000667C, 0x00000004)   // CAR PLLP_OUT5
                Memory32Fixed (ReadWrite, 0x7000E6D4, 0x00000004)   // PMC GPU clamp
                Memory32Fixed (ReadWrite, 0x70019970, 0x00000008)   // MC flush
                Memory32Fixed (ReadWrite, 0x70019AA8, 0x00000008)   // MC GPU ASID
                Memory32Fixed (ReadOnly, 0x70000804, 0x00000004)    // HIDREV
                Memory32Fixed (ReadOnly, 0x7000F930, 0x00000004)    // fuses
                Memory32Fixed (ReadOnly, 0x7000FB04, 0x00000004)
                Memory32Fixed (ReadWrite, 0x60004414, 0x0000001C)   // LIC bank 4: nonstall SPI 158 to the CPU
                // GPUDISPLAY=1: display ownership for the WDDM display build of the driver
                // (their SWITCH_LITE_GPU_POST): the POST framebuffer Hekate and UEFI scan out,
                // Display A's registers and its interrupt (third, after the GPU lines).
                Memory32Fixed (ReadWrite, 0xF5A00000, 0x00384000)   // POST framebuffer
                Memory32Fixed (ReadWrite, 0x54200000, 0x00004000)   // Display A
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 189 }  // stall
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 190 }  // nonstall
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 105 }  // Display A
            })
            Method (_STA, 0, NotSerialized)
            {
                Return (0x0F)
            }
        }

    } // Scope(_SB)
}
