#!/usr/bin/env python3
"""List .inf files referenced by DSC/FDF/fdf.inc that do not exist under the package roots. Exit 1 if any."""
import re, sys, pathlib
work = pathlib.Path(sys.argv[1]).resolve()          # directory holding edk2/ and NintendoSwitchPkg/
roots = [work/'edk2', work]
files = [p for p in (work/'NintendoSwitchPkg').rglob('*') if p.suffix in ('.dsc','.fdf','.inc') or p.name.endswith('.fdf.inc')]
missing = {}
for f in files:
    if 'archive' in f.parts or 'tests' in f.parts: continue
    for ln, line in enumerate(f.read_text(errors='ignore').splitlines(), 1):
        line = line.split('#',1)[0]
        for m in re.finditer(r'([A-Za-z0-9_./\-$()]+\.inf)', line, re.I):
            ref = m.group(1)
            if '$(' in ref: continue
            if not any((r/ref).exists() for r in roots):
                missing.setdefault(ref, []).append(f"{f.name}:{ln}")
for k, v in sorted(missing.items()):
    print(f"MISSING {k}  <- {', '.join(v[:3])}")
print(f"{len(missing)} missing reference(s)")
sys.exit(1 if missing else 0)
