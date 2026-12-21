#!/usr/bin/env python3
"""Read a Switch Lite SD card (READ ONLY) and write winarm-target.h + startnet.cmd for it.
  Windows (administrator):  py -3 lite_card_header.py \\\\.\\PhysicalDrive2 out_dir
  Linux:                    sudo python3 lite_card_header.py /dev/sdX out_dir
The checks and the templates are ruje0504-2/winx configure-target.py, downloaded at a fixed commit."""
import argparse, importlib.util, os, stat, struct, sys, tempfile, types, urllib.request
from pathlib import Path

COMMIT = "5fd4994bf6f3f8d3d30719c6c49ed846a46d6770"
BASE = ("https://raw.githubusercontent.com/ruje0504-2/winx/" + COMMIT +
        "/WindowsDrivers/t214/Hoag/drivers/Tegra210Sdhc/winarm/")

def device_size(f, path):
    if os.name == "nt" and path.startswith("\\\\.\\"):
        import ctypes, msvcrt
        from ctypes import wintypes
        out, got = ctypes.c_ulonglong(), wintypes.DWORD()
        ok = ctypes.windll.kernel32.DeviceIoControl(
            wintypes.HANDLE(msvcrt.get_osfhandle(f.fileno())), 0x0007405C,  # IOCTL_DISK_GET_LENGTH_INFO
            None, 0, ctypes.byref(out), 8, ctypes.byref(got), None)
        if not ok:
            sys.exit("cannot read the disk size (run as administrator, check the drive number)")
        return out.value
    size = f.seek(0, os.SEEK_END)
    f.seek(0)
    return size

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("card")
    ap.add_argument("output", type=Path)
    ap.add_argument("--expose-fat32", action="store_true")
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        for name in ("configure-target.py", "winarm-target.h.in", "startnet.cmd.in"):
            urllib.request.urlretrieve(BASE + name, os.path.join(tmp, name))
        spec = importlib.util.spec_from_file_location("ct", os.path.join(tmp, "configure-target.py"))
        ct = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(ct)
        with open(a.card, "rb", buffering=0) as f:      # read only
            size = device_size(f, a.card)
            # configure-target accepts image files only: report the device as a file of the same size
            ct.os = types.SimpleNamespace(fstat=lambda _: types.SimpleNamespace(st_mode=stat.S_IFREG, st_size=size))
            try:
                fields = ct.identity(f, a.expose_fat32)
            except (OSError, ValueError, struct.error) as e:
                sys.exit("this card does not have the layout the Lite firmware needs: %s" % e)
        a.output.mkdir(parents=True, exist_ok=True)
        for name in ("winarm-target.h", "startnet.cmd"):
            data = Path(tmp, name + ".in").read_bytes()
            for k, v in fields.items():
                data = data.replace(("@%s@" % k).encode(), v.encode())
            (a.output / name).write_bytes(data)
    print("written: %s (winarm-target.h, startnet.cmd)" % a.output)

if __name__ == "__main__":
    main()
