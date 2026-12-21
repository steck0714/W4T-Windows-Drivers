# Build info: HDH-001

- model: HDH-001
- commit: 59ce90b9a2f3529aab2985569d2a0e721f603944
- built: 2026-12-21 06:30:12Z
- WDK for most drivers: 10.0.19041.0 (a driver with its own wdk entry, e.g. Wi-Fi, uses that one)
- signed with: a new self-signed certificate made by this run

| driver | kit | result | note |
|---|---|---|---|
| swoahello | Switch-Stage0 | OK (optional) |  |
| tegra210gpio | Switch-Stage1 | OK |  |
| tegra210i2c | Switch-Stage3 | OK |  |
| switchtouch | Switch-Touch | OK |  |
| switchpwrbtn | Switch-PowerButton | OK |  |
| switchfan | Switch-Fan | OK |  |
| switchbattery | Switch-Battery | OK |  |
| switchrtc | Switch-Rtc | OK |  |
| switchbt | Switch-Bluetooth | OK |  |
| switchsio | Switch-Sensor | OK |  |
| tegraxusb | Switch-Xusb | OK |  |
| nvtsdhc | Switch-Sd | OK |  |
| switchaudio | Switch-Audio | OK |  |
| swoadiag | Switch-UsbDiag | OK (optional) |  |
| switchcpu | Switch-CpuClock | OK (optional) |  |
| switchwifi | Switch-Wifi | OK (optional) |  |

OK = built strict (/W4 /WX). WARN = built only with warnings allowed (newer clang). FAIL = no driver; see logs/.
**Test-signed only**: install SwitchWOA-Test.cer (Trusted Root + Trusted Publishers) and turn test signing on. Not verified on a real Switch by this build.
