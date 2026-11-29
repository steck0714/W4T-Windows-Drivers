#!/usr/bin/env python3
"""Static checks for the Rescue / installer scripts. No Windows needed.

Checks (each prints OK or FAIL):
  1. Every `call :label` / `goto label` in the .cmd files points at a label that exists in that file.
  2. The .cmd files are ASCII only (a stock WinPE console cannot show Japanese) and use CRLF.
  3. Winx-Install.cmd: bcdboot is only ever run after :bak_file and :rescue_snap, and the Rescue files
     are compared afterwards.
  4. Rescue-Menu.cmd never calls bcdboot, format, or diskpart clean/format.
  5. SwitchBootEntries.c lists the Rescue loader path, and no longer treats WINX_INSTALL_HERE.txt as proof of WinPE.
  6. RescueSdBoot.c and Build-WinxPE.ps1 agree on the Rescue marker text and the file names.
  7. The hekate id is at most 7 characters (checked when the SwitchPatcher Hekate.cs is given with --hekate).

This proves only that the text is consistent. It does not prove that anything boots.
Usage: python3 tools/check_rescue.py [--hekate path/to/Hekate.cs]
"""
import re, sys, pathlib

root = pathlib.Path(__file__).resolve().parent.parent
inst = root / "extras/winpe/installer"
pkg = root / "snapshot/NintendoSwitchPkg/Library/PlatformBootManagerLib"
fails = 0

def ok(cond, msg):
    global fails
    print(("OK   " if cond else "FAIL ") + msg)
    if not cond:
        fails += 1

def text(p):
    return p.read_bytes().decode("utf-8")

cmds = ["Winx-Install.cmd", "Rescue-Menu.cmd", "rescue-startnet.cmd", "startnet-install.cmd",
        "SwitchWOA-SetupComplete.cmd"]

# 1 labels
for name in cmds[:4]:
    t = text(inst / name)
    labels = set(m.group(1).lower() for m in re.finditer(r"^:([A-Za-z0-9_]+)", t, re.M))
    missing = set()
    for m in re.finditer(r"(?:call|goto)\s+:?([A-Za-z0-9_]+)", t, re.I):
        w = m.group(1).lower()
        if w in ("eof",):
            continue
        # `call :x` and `goto x` need a label; `call "file"` / `call something.cmd` do not match this pattern
        before = t[max(0, m.start() - 0):m.end()]
        if before.lower().startswith("call") and ":" not in before.split()[1][:1]:
            continue
        if w not in labels:
            missing.add(w)
    ok(not missing, f"{name}: every call/goto target has a label" + (f"  missing: {sorted(missing)}" if missing else ""))

# 2 ascii + crlf
for name in cmds:
    b = (inst / name).read_bytes()
    ok(all(c < 128 for c in b), f"{name}: ASCII only")
    ok(b.count(b"\n") == b.count(b"\r\n"), f"{name}: CRLF line endings")

# 3 installer order around bcdboot
t = text(inst / "Winx-Install.cmd")
i_bak = t.find("call :bak_file")
i_before = t.find('call :rescue_snap "%LOGDIR%\\rescue-before.txt"')
i_bcd = t.find("\nbcdboot ")
i_after = t.find('call :rescue_snap "%LOGDIR%\\rescue-after.txt"')
ok(0 < i_bak < i_before < i_bcd < i_after, "Winx-Install.cmd: backup -> snapshot -> bcdboot -> snapshot")
ok(t.count("\nbcdboot ") == 1, "Winx-Install.cmd: bcdboot is called in exactly one place")
ok(re.search(r'if /i "!ans!"=="H"', t) is not None, "Winx-Install.cmd: menu item H is wired")
ok('if not exist "!_bcd!.winx-bak"' not in t and 'if not exist "!_bv!\\EFI\\Boot\\bootaa64.efi.winx-bak"' not in t,
   "Winx-Install.cmd: no 'first copy only' backup line is left in :s_boot")

# 4 rescue menu never does the installer's destructive work
r = "\n".join(l for l in text(inst / "Rescue-Menu.cmd").lower().splitlines() if not l.lstrip().startswith(("rem ", "echo "))) + "\n"
for bad in ("bcdboot", "format ", "clean all", "\nformat", "dism /apply", "/apply-image"):
    ok(bad not in r, f"Rescue-Menu.cmd does not contain '{bad.strip()}'")

# 5 bl33 detection
c = text(pkg / "SwitchBootEntries.c")
ok("EFI\\\\SwitchRescue\\\\bootmgfw.efi" in c, "SwitchBootEntries.c lists the Rescue loader")
ok('PathExists (Root, L"\\\\WINX_INSTALL_HERE.txt")' not in c, "SwitchBootEntries.c: the marker file no longer marks WinPE")
ok("mWinPeLoaders" in c, "SwitchBootEntries.c: WinPE loaders are matched by path")

# 6 consistency
sd = text(pkg / "RescueSdBoot.c")
ps = text(inst / "Build-WinxPE.ps1")
m1 = re.search(r'Expected\[\]\s*=\s*"([^"]+)"', sd)
marker = m1.group(1).replace("\\n", "") if m1 else None
ok(marker is not None and marker in ps, f"RescueSdBoot.c marker {marker!r} is what Build-WinxPE.ps1 writes")
for f in ("EFI\\\\SwitchRescue\\\\BCD", "boot\\\\rescue.sdi", "sources\\\\rescue.wim"):
    ok(f in sd, f"RescueSdBoot.c checks {f.replace(chr(92)*2, chr(92))}")
for f in ("EFI\\SwitchRescue\\BCD", "boot\\rescue.sdi", "sources\\rescue.wim"):
    ok(f in ps, f"Build-WinxPE.ps1 lists {f}")

# 7 hekate id
if "--hekate" in sys.argv:
    h = text(pathlib.Path(sys.argv[sys.argv.index("--hekate") + 1]))
    m = re.search(r'RescueEntryId\s*=\s*"([^"]+)"', h)
    ok(m is not None and len(m.group(1)) <= 7, f"hekate Rescue id {m.group(1) if m else None!r} is 1-7 characters")

print("\nFAILED" if fails else "\nALL CHECKS PASSED", f"({fails} failure(s))" if fails else "")
sys.exit(1 if fails else 0)
