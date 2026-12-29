#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Write a copy of an INF without the given CopyFiles sections and the files they list.

CI does not build the user-mode half of some upstream drivers (switchdisplay's GPU mode needs swrumd.dll and
DXVK + NVK). Inf2Cat fails when the INF names a file that is not there, so the package is built from a copy that
only names what CI has. The upstream INF in the repository stays unchanged.

  filter_inf.py IN.inf OUT.inf --drop-section SwDisp_UmdCopy --drop-section SwDisp_DxvkCopy
"""
import argparse, os, re, sys


def filter_inf(text, drop):
    drop_l = {d.lower() for d in drop}
    lines = text.splitlines(keepends=True)
    section, dropped_files, found = "", set(), set()
    for line in lines:
        m = re.match(r"\s*\[([^\]]+)\]", line)
        if m:
            section = m.group(1).strip().lower()
            if section in drop_l:
                found.add(section)
            continue
        body = line.split(";")[0].strip()
        if section in drop_l and body:
            # "destination,source": SourceDisksFiles lists the source name
            parts = [p.strip().lower() for p in body.split(",")]
            dropped_files.add(parts[1] if len(parts) > 1 and parts[1] else parts[0])
    missing = drop_l - found
    if missing:
        raise ValueError("section(s) not in the INF: %s" % ", ".join(sorted(missing)))

    out, section = [], ""
    for line in lines:
        m = re.match(r"\s*\[([^\]]+)\]", line)
        if m:
            section = m.group(1).strip().lower()
        if section in drop_l:
            continue
        body = line.split(";")[0]
        key = body.split("=")[0].strip().lower()
        if section == "destinationdirs" and key in drop_l:
            continue
        if section.startswith("sourcedisksfiles") and key in dropped_files:
            continue
        if key == "copyfiles" and "=" in body:
            keep = [v.strip() for v in body.split("=", 1)[1].split(",") if v.strip().lower() not in drop_l]
            eol = line[len(line.rstrip("\r\n")):]
            if not keep:
                continue
            line = "CopyFiles = %s%s" % (", ".join(keep), eol)
        out.append(line)
    return "".join(out)


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("dst")
    ap.add_argument("--drop-section", action="append", required=True)
    a = ap.parse_args(argv)
    raw = open(a.src, "rb").read()
    enc = "utf-16" if raw[:2] in (b"\xff\xfe", b"\xfe\xff") else ("utf-8-sig" if raw[:3] == b"\xef\xbb\xbf" else "utf-8")
    try:
        result = filter_inf(raw.decode(enc), a.drop_section)
    except ValueError as e:
        print("filter_inf: %s: %s" % (a.src, e), file=sys.stderr)
        return 1
    os.makedirs(os.path.dirname(os.path.abspath(a.dst)), exist_ok=True)
    with open(a.dst, "wb") as f:
        f.write(result.encode(enc))
    return 0


if __name__ == "__main__":
    sys.exit(main())
