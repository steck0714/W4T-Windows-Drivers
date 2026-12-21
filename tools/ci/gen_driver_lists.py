#!/usr/bin/env python3
"""Check and extend the per-model driver lists (tools/ci/drivers-*.json).

The lists are read by tools/ci/Build-AllDrivers.ps1. Most of an entry follows from the tree
(directory, main source, INF), so this tool derives that part and only keeps what a human decides
(kit, libs, defines, optional, wdm, ...).

  python tools/ci/gen_driver_lists.py            # check every model built by CI (exit 1 on a real error)
  python tools/ci/gen_driver_lists.py --write    # append a stub entry for each unlisted driver folder
  python tools/ci/gen_driver_lists.py --model HDH-001 --write

Errors (exit 1): invalid JSON, unknown key, duplicate name/dir, a listed folder, source or INF that does not exist.
Warnings: a driver folder (INF + src/) that is not listed, a src/*.c(pp) that no listed source includes,
a kit folder that does not exist (the kit is then assembled from the build output only).
--write never edits or reorders existing entries: it appends one line per unlisted driver, marked "optional": true
so a new stub cannot break the run until someone adds its libs/defines and removes the flag.
Folders can be skipped on purpose with "ignore_dirs" in build/models.json for that model (SwitchWifi on HAC-001 is a
package-only folder; SwitchTouch on HDH-001 is the pre-rename copy of SwitchLiteTouch).
"""
import argparse, glob, json, os, re, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
KNOWN = {"name", "kit", "dir", "sources", "inf", "libs", "defines", "includes", "repo_includes", "optional", "script", "script_out",
         "wdm", "force_include", "wdk", "kmdf", "ntddi", "note", "comment", "_comment",
         "inf_drop_sections"}
INCLUDE_RE = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.M)


def entry_text(e):
    parts = []
    for k, v in e.items():
        parts.append(f'"{k}": {json.dumps(v)}')
    return "  { " + ", ".join(parts) + " }"


def stub_for(root: Path, kits: Path, d: str):
    p = root / d
    infs = sorted(p.glob("*.inf"))
    srcs = sorted(x for x in (p / "src").glob("*") if x.suffix in (".c", ".cpp"))
    if not infs or not srcs:
        return None
    inf = infs[0].name
    stem = infs[0].stem
    main = next((s for s in srcs if s.stem == stem), srcs[0])
    base = d[6:] if d.startswith("Switch") and len(d) > 6 else d
    kit = f"Switch-{base}"
    if not (kits / kit).is_dir():
        alt = [k.name for k in kits.glob("*") if k.name.lower().replace("-", "") == f"switch{base}".lower()]
        kit = alt[0] if alt else kit
    return {"name": stem, "kit": kit, "dir": d, "sources": [f"src/{main.name}"], "inf": inf, "optional": True}


def included(p: Path, seen=None):
    """Files (by basename) reachable by quoted #include from p."""
    seen = seen if seen is not None else set()
    try:
        text = p.read_text(errors="replace")
    except OSError:
        return seen
    for inc in INCLUDE_RE.findall(text):
        q = (p.parent / inc)
        if q.exists() and q.resolve() not in seen:
            seen.add(q.resolve())
            included(q, seen)
    return seen


def check_model(key, m, write):
    errors, warns = [], []
    cfg = ROOT / m["ci_config"]
    root, kits = ROOT / m["driver_root"], ROOT / m["kits_dir"]
    try:
        text = cfg.read_text()
        lst = json.loads(text)
    except Exception as ex:  # noqa: BLE001
        return [f"{cfg.name}: {ex}"], []
    seen_n, seen_d = set(), set()
    for i, e in enumerate(lst):
        tag = f"{cfg.name}[{e.get('name', i)}]"
        for k in e:
            if k not in KNOWN:
                errors.append(f"{tag}: unknown key '{k}'")
        for k in ("name", "kit", "dir", "sources"):
            if k not in e:
                errors.append(f"{tag}: missing '{k}'")
        if "inf" not in e:
            errors.append(f"{tag}: missing 'inf' (use null for a driver without an INF)")
        if e.get("name") in seen_n:
            errors.append(f"{tag}: duplicate name")
        seen_n.add(e.get("name"))
        if e.get("dir") in seen_d:
            errors.append(f"{tag}: duplicate dir {e.get('dir')}")
        seen_d.add(e.get("dir"))
        d = root / e.get("dir", "?")
        if not d.is_dir():
            errors.append(f"{tag}: folder {e.get('dir')} does not exist")
            continue
        for s in e.get("sources", []):
            if not (d / s).exists():
                errors.append(f"{tag}: source {s} does not exist")
        if e.get("inf") and not (d / e["inf"]).exists():
            errors.append(f"{tag}: INF {e['inf']} does not exist")
        if not (kits / e.get("kit", "?")).is_dir():
            warns.append(f"{tag}: kit folder {e.get('kit')} does not exist (kit is made from the build output only)")
        reach = {(d / s).resolve() for s in e.get("sources", []) if (d / s).exists()}
        for s in list(reach):
            reach |= included(s)
        for f in sorted((d / "src").glob("*")) if (d / "src").is_dir() else []:
            if f.suffix in (".c", ".cpp") and f.resolve() not in reach:
                warns.append(f"{tag}: src/{f.name} is neither listed nor #included by a listed source")
    used = {e.get("kit") for e in lst}
    for k in sorted(p.name for p in kits.iterdir() if p.is_dir()) if kits.is_dir() else []:
        if k not in used:
            warns.append(f"kit folder {k} is used by no entry (fine for app / script-only kits)")
    ignore = set(m.get("ignore_dirs", []))
    new = []
    for d in sorted(p.name for p in root.iterdir() if p.is_dir()):
        if d in seen_d or d in ignore:
            continue
        st = stub_for(root, kits, d)
        if st:
            warns.append(f"{cfg.name}: driver folder {d} ({st['inf']}) is not listed" + (" -> stub appended" if write else " (run --write)"))
            new.append(st)
    if write and new:
        i = text.rstrip().rfind("]")
        body = text[:i].rstrip()
        sep = "" if body.endswith("[") else ","
        cfg.write_text(body + sep + "\n" + ",\n".join(entry_text(s) for s in new) + "\n]\n")
    return errors, warns


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--model", help="only this model number (e.g. HDH-001)")
    ap.add_argument("--write", action="store_true", help="append stubs for unlisted driver folders")
    ap.add_argument("--strict", action="store_true", help="treat warnings as errors")
    a = ap.parse_args()
    models = json.loads((ROOT / "build/models.json").read_text())["models"]
    bad = 0
    for key, m in models.items():
        if m.get("build") != "ci" or (a.model and a.model != key):
            continue
        errors, warns = check_model(key, m, a.write)
        print(f"== {key} ({m['ci_config']}): {len(errors)} error(s), {len(warns)} warning(s)")
        for x in errors:
            print("  ERROR", x)
        for x in warns:
            print("  warn ", x)
        bad += len(errors) + (len(warns) if a.strict else 0)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
