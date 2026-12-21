#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Every INF of drivers-t210.json, after its drop list, may only name the .sys that CI builds."""
import json, os, re, sys, unittest

CI = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.dirname(os.path.dirname(CI))
sys.path.insert(0, CI)
from filter_inf import filter_inf


class T(unittest.TestCase):
    def test_t210_infs_name_only_built_files(self):
        for d in json.load(open(os.path.join(CI, "drivers-t210.json"), encoding="utf-8")):
            if not d.get("inf"):
                continue
            path = os.path.join(ROOT, "drivers", "t210-icosa", "drivers", d["dir"], d["inf"])
            text = open(path, encoding="utf-8-sig").read()
            if d.get("inf_drop_sections"):
                text = filter_inf(text, d["inf_drop_sections"])
            sect = re.search(r"(?ims)^\[SourceDisksFiles[^\]]*\]\s*$(.*?)(?=^\[|\Z)", text)
            names = [l.split("=")[0].strip().lower() for l in (sect.group(1).splitlines() if sect else [])
                     if "=" in l.split(";")[0]]
            # a driver with its own build script also builds its user-mode service
            built = [d["name"] + ".sys"] + ([d["name"] + "svc.exe"] if d.get("script") else [])
            self.assertEqual([n for n in names if n not in built], [], d["name"])

    def test_unknown_section_is_an_error(self):
        with self.assertRaises(ValueError):
            filter_inf("[Version]\n", ["NoSuchCopy"])


if __name__ == "__main__":
    unittest.main()
