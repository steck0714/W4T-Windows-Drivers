#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Get an ARM64 Windows 11 install.wim on Linux (no Windows PC needed).

    python3 -I w4t_getwim.py --iso Win11_arm64.iso --out ~/w4t-windows
    python3 -I w4t_getwim.py --uup 23H2 --language ja-jp --out ~/w4t-windows

--iso takes install.wim/.esd out of an ISO you have. --uup asks UUP dump for the newest retail ARM64
build of that version and runs its own Linux script, which downloads from Microsoft's update servers
and builds an ISO (the same source the build-winx-iso workflow uses). Needs several GB free.
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import urllib.parse
import urllib.request
import zipfile

VERSIONS = {"21H2": "22000", "22H2": "22621", "23H2": "22631"}
API = "https://api.uupdump.net/listid.php"
GET = "https://uupdump.net/get.php"
TOOLS = ("aria2c", "cabextract", "wimlib-imagex", "chntpw", "genisoimage", "7z")


def need(tools):
    missing = [t for t in tools if not shutil.which(t)]
    if missing:
        sys.exit(f"missing: {', '.join(missing)}\n  sudo apt install aria2 cabextract wimtools chntpw "
                 "genisoimage p7zip-full")


def pick_build(response, number):
    """Newest retail ARM64 Windows 11 entry of a listid.php answer."""
    builds = response.get("response", {}).get("builds") or []
    if isinstance(builds, dict):
        builds = [builds] if "uuid" in builds else list(builds.values())
    skip = ("insider", "preview", "cumulative", ".net", "hotfix")
    hits = [b for b in builds
            if b.get("arch") == "arm64" and str(b.get("build", "")).startswith(number + ".")
            and str(b.get("title", "")).startswith("Windows 11")
            and not any(word in b["title"].lower() for word in skip)]
    if not hits:
        sys.exit(f"UUP dump lists no retail ARM64 build {number}. Use --uup-id or --iso.")
    return max(hits, key=lambda b: int(b.get("created") or 0))


def extract_wim(iso, out):
    need(("7z",))
    listing = subprocess.run(["7z", "l", "-ba", "-slt", iso], check=True, capture_output=True, text=True).stdout
    names = [line[7:] for line in listing.splitlines() if line.startswith("Path = ")]
    wanted = [n for n in names if n.replace("\\", "/").lower() in ("sources/install.wim", "sources/install.esd")]
    if not wanted:
        sys.exit(f"{iso}: no sources/install.wim or install.esd")
    target = os.path.join(out, os.path.basename(wanted[0].replace("\\", "/")).lower())
    if os.path.exists(target):
        sys.exit(f"{target} already exists")
    subprocess.run(["7z", "e", "-y", f"-o{out}", iso, wanted[0]], check=True)
    extracted = os.path.join(out, os.path.basename(wanted[0].replace("\\", "/")))
    os.replace(extracted, target)
    return target


def build_iso(uup_id, number, language, edition, out):
    need(TOOLS)
    if not uup_id:
        with urllib.request.urlopen(f"{API}?search={number}&sortByDate=1", timeout=60) as r:
            build = pick_build(json.load(r), number)
        print("UUP build:", build["title"], build["uuid"])
        uup_id = build["uuid"]
    work = os.path.join(out, "uup")
    os.makedirs(work, exist_ok=True)
    query = urllib.parse.urlencode({"id": uup_id, "pack": language, "edition": edition, "autodl": 2})
    package = os.path.join(work, "uup.zip")
    urllib.request.urlretrieve(f"{GET}?{query}", package)
    with zipfile.ZipFile(package) as z:
        z.extractall(work)        # ZipFile drops absolute paths and ".." from member names
    script = os.path.join(work, "uup_download_linux.sh")
    if not os.path.isfile(script):
        sys.exit("the UUP dump package has no uup_download_linux.sh (see uup.zip)")
    subprocess.run(["bash", "uup_download_linux.sh"], cwd=work, check=True)
    isos = [os.path.join(work, n) for n in os.listdir(work) if n.lower().endswith(".iso")]
    if not isos:
        sys.exit("the UUP dump script made no ISO; see its output above")
    return max(isos, key=os.path.getmtime)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    source = ap.add_mutually_exclusive_group(required=True)
    source.add_argument("--iso", help="ARM64 Windows 11 ISO")
    source.add_argument("--uup", choices=sorted(VERSIONS), help="build one from UUP dump")
    ap.add_argument("--uup-id", default="", help="a specific UUP dump build id (with --uup)")
    ap.add_argument("--language", default="ja-jp")
    ap.add_argument("--edition", default="professional")
    ap.add_argument("--out", required=True, help="folder for the result (not on the target partitions)")
    args = ap.parse_args(argv)
    out = os.path.abspath(args.out)
    os.makedirs(out, exist_ok=True)
    iso = args.iso or build_iso(args.uup_id, VERSIONS[args.uup], args.language, args.edition, out)
    wim = extract_wim(iso, out)
    subprocess.run(["wimlib-imagex", "info", wim], check=False)
    print(f"\nimage: {wim}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
