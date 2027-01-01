#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
import struct
import sys

BUCKETS = (b"tegragpurender_startdevice\0", b"tegragpurender_adddevice\0")
STAGES = ("Unavailable", "Added", "Entering", "Permit", "Resources", "Hardware", "Panel", "Complete")


def records(data):
    for bucket in BUCKETS:
        at = data.find(bucket)
        if at < 0:
            continue
        for off in range(at, min(at + 0x400, len(data) - 19), 4):
            version, kind, available, stage, status = struct.unpack_from("<5I", data, off)
            if version == 1 and kind < 8 and available == 1 and stage < len(STAGES):
                yield STAGES[stage], status
                return


def main(paths):
    for path in paths:
        with open(path, "rb") as f:
            data = f.read()
        if data[:8] != b"PAGEDU64" or len(data) < 0x60:
            print(f"{path}: not a 64-bit kernel dump")
            continue
        code = struct.unpack_from("<I", data, 0x38)[0]
        params = struct.unpack_from("<4Q", data, 0x40)
        print(f"{path}: bugcheck 0x{code:X} reason {params[0]} status 0x{params[1] & 0xffffffff:08X}")
        found = list(records(data))
        for stage, status in found:
            print(f"  tegragpurender stopped at stage {stage}, status 0x{status:08X}")
        if not found:
            print("  no tegragpurender startup record")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit("usage: read_startup_livedump.py WATCHDOG.dmp ...")
    main(sys.argv[1:])
