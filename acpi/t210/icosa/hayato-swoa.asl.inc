        // ---- hayato41200/Windows-for-Switch nodes for the hayato41200 SwitchDisplay / SwitchGpu drivers ----
        // Copied from hayato41200/Windows-for-Switch main (83a5d7d, UEFI R448H) AcpiTables/Dsdt/Dsdt.asl,
        // unchanged except for the #if guards. Both are OPT-IN and OFF by default (no change to existing builds):
        //   -D SWITCH_HAYATO_DISPLAY=1   ACPI\SWOA0E01  built-in panel (switchdisplay.sys, SwitchIdd panel path)
        //   -D SWITCH_HAYATO_GPU=1       ACPI\SWOA0F01  GM20B (switchgpu.sys, SwitchRender); R447 added the two
        //                                GPU interrupts (SPI 157/158 = GSIV 0xBD/0xBE)
        // They are mutually exclusive with this tree's own Erista node (SWITCH_ERISTA_GPU, ACPI\SWOA0F02,
        // TegraGpu) and with the Lite nodes (SWITCH_LITE_GPU / SWITCH_LITE_DISPLAY), which use the same names.
        // SWITCH_HAYATO_GPU also needs PWRB's MAX77620 0x3C connection to be Shared (apply_hayato_patch.py).
#if defined(SWITCH_HAYATO_DISPLAY) && !defined(SWITCH_LITE_DISPLAY)
        // R408: built-in panel for switchdisplay.sys (ACPI\SWOA0E01), a WDDM
        // display-only driver. coreboot sets up DSI-A and DC-A window A on the
        // GOP framebuffer (0xDFB80000, UEFI "Display Reserved"). The
        // framebuffer is NOT a resource here: R407 listed it first and Windows
        // then did not boot (noise on the panel) even without the driver. DC-A
        // and DSI-A are for the display power-off (screen off). No interrupt:
        // R409 added the DC-A interrupt (GSIV 105) and Windows then stopped
        // the display-only adapter right after start (problem 43, status
        // 0xC00000E5) whatever the driver did, so vsync stays timer-paced.
        Device (DISP)
        {
            Name (_HID, "SWOA0E01")
            Name (_UID, Zero)
            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x54200000, 0x00040000)   // DC-A
                Memory32Fixed (ReadWrite, 0x54300000, 0x00040000)   // DSI-A
            })

            Method (_STA, 0, NotSerialized)
            {
                Return (0x0F)
            }
        }
#endif
#if defined(SWITCH_HAYATO_GPU) && !defined(SWITCH_ERISTA_GPU) && !defined(SWITCH_LITE_GPU)
        // R410: GM20B GPU for the switchgpu.sys test driver (ACPI\SWOA0F01),
        // GPU bring-up stage A (power the GPU, read NV_PMC_BOOT_0). Order
        // matters (the driver takes them by position): BAR0 (PRI), BAR1,
        // MAX77621 VDD_GPU on I2C5 0x1C, MAX77620 on I2C5 0x3C (its GPIO6 is
        // the VDD_GPU enable; PWRB uses the same chip, so Shared).
        // R447: GPU stage E3 - the two GPU interrupts, after the I2C entries so
        // the earlier positions stay: stall SPI 157 (GSIV 189) and nonstall
        // SPI 158 (GSIV 190), level high as in tegra210-soc-base.dtsi.
        // Without the driver nothing touches the GPU: its rail stays off.
        Device (GPU0)
        {
            Name (_HID, "SWOA0F01")
            Name (_UID, Zero)
            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x57000000, 0x01000000)   // BAR0
                Memory32Fixed (ReadWrite, 0x58000000, 0x01000000)   // BAR1
                I2cSerialBusV2 (0x001C, ControllerInitiated, 400000, AddressingMode7Bit, "\\_SB.I2C5", 0x00, ResourceConsumer, , Exclusive, )
                I2cSerialBusV2 (0x003C, ControllerInitiated, 400000, AddressingMode7Bit, "\\_SB.I2C5", 0x00, ResourceConsumer, , Shared, )
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 0x000000BD }   // stall (SPI 157)
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 0x000000BE }   // nonstall (SPI 158)
            })

            Method (_STA, 0, NotSerialized)
            {
                Return (0x0F)
            }
        }
#endif
