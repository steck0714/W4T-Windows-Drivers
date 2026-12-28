# Build info: HAC-001

- model: HAC-001
- commit: 74be7f30c2aac5008011a2b338ceb36b22ba90b6
- built: 2026-12-28 05:07:12Z
- WDK for most drivers: 10.0.19041.0 (a driver with its own wdk entry, e.g. Wi-Fi, uses that one)
- signed with: a new self-signed certificate made by this run

| driver | kit | result | note |
|---|---|---|---|
| swoahello | Switch-Stage0 | OK |  |
| tegra210gpio | Switch-Stage1 | OK |  |
| tegra210i2c | Switch-Stage3 | OK |  |
| switchfan | Switch-Fan | OK |  |
| switchcpu | Switch-CpuClock | OK |  |
| switchbattery | Switch-Battery | OK |  |
| switchpwrbtn | Switch-PowerButton | OK |  |
| switchrtc | Switch-Rtc | OK |  |
| switchsensor | Switch-Sensor | OK |  |
| switchtouch | Switch-Touch | OK |  |
| switchbt | Switch-Bluetooth | OK |  |
| nvtsdhc | Switch-Sd | OK |  |
| switchaudio | Switch-Audio | OK |  |
| swoadiag | Switch-UsbDiag | OK |  |
| switchwprobe | Switch-Wifi-Probe | OK (optional) |  |
| switchwlan | Switch-Wlan | OK |  |
| switchdisplay | Switch-Display | FAIL (optional) | compile failed: D:\a\W4T-Windows-Drivers\W4T-Windows-Drivers\drivers\t210-icosa\drivers\SwitchDisplay\src\switchdisplay.c |
| switchgpu | Switch-Gpu | OK (optional) |  |
| switchjoy | Switch-Joy | OK (optional) |  |
| switchwifi | Switch-Wifi-Erista | OK (optional) |  |

OK = built strict (/W4 /WX). WARN = built only with warnings allowed (newer clang). FAIL = no driver; see logs/.
**Test-signed only**: install SwitchWOA-Test.cer (Trusted Root + Trusted Publishers) and turn test signing on. Not verified on a real Switch by this build.
