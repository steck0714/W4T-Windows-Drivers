        // ---- Erista (T210) PoFx platform extension (PEP) node, opt-in: SWITCH_ERISTA_PEP ----
        // Included inside Scope(_SB). Binds drivers/t210-icosa/drivers/Tegra210Power
        // (tegra210pep.sys, ACPI\SWOA1001). The HID differs from the Lite PEP0
        // (SWOA0E01) on purpose: SWOA0E01 is the Erista display node here.
        // The driver ships with Parameters\EnableIdle=0, so it accepts no device and
        // changes nothing until someone sets EnableIdle=1 on a real unit.
        // Erista has no Mariko-only ATF SC7 path (hekate provides sc7entry/sc7exit);
        // see drivers/t210-icosa/drivers/Tegra210Power/README.md.
        Device(PEP0)
        {
            Name(_HID, "SWOA1001")
            Name(_UID, 0)
            Method(_STA, 0, NotSerialized) { Return (0x0F) }
        }

