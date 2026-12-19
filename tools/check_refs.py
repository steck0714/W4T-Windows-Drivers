#!/usr/bin/env python3
"""List .inf files referenced by DSC/FDF/fdf.inc that do not exist under the package roots. Exit 1 if any."""
import re, sys, pathlib
# usage: check_refs.py <work dir> [--skip MACRO ...]   --skip: blocks under "!ifdef MACRO" are not built, so their .inf refs are not checked
args = sys.argv[1:]
skip = {args[i + 1] for i, a in enumerate(args) if a == "--skip" and i + 1 < len(args)}
work = pathlib.Path(args[0]).resolve()              # directory holding edk2/ and NintendoSwitchPkg/
roots = [work/'edk2', work]
files = [p for p in (work/'NintendoSwitchPkg').rglob('*') if p.suffix in ('.dsc','.fdf','.inc') or p.name.endswith('.fdf.inc')]
missing = {}
for f in files:
    if 'archive' in f.parts or 'tests' in f.parts: continue
    stack = []   # [opened_by_skipped_ifdef, currently_skipped]; every other conditional counts as active (checked)
    for ln, line in enumerate(f.read_text(errors='ignore').splitlines(), 1):
        line = line.split('#',1)[0]
        d = re.match(r'\s*!(ifdef|ifndef|if|else|elseif|endif)\b\s*(\w*)', line)
        if d:
            kw, arg = d.groups()
            if kw in ('ifdef', 'ifndef', 'if'):
                hit = kw == 'ifdef' and arg in skip
                stack.append([hit, hit])
            elif kw in ('else', 'elseif') and stack and stack[-1][0]:
                stack[-1][1] = False
            elif kw == 'endif' and stack:
                stack.pop()
            continue
        if any(x[1] for x in stack): continue
        for m in re.finditer(r'([A-Za-z0-9_./\-$()]+\.inf)', line, re.I):
            ref = m.group(1)
            if '$(' in ref: continue
            if not any((r/ref).exists() for r in roots):
                missing.setdefault(ref, []).append(f"{f.name}:{ln}")
for k, v in sorted(missing.items()):
    print(f"MISSING {k}  <- {', '.join(v[:3])}")
print(f"{len(missing)} missing reference(s)")
sys.exit(1 if missing else 0)
