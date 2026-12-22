# SPDX-License-Identifier: GPL-2.0-only
"""Tests for w4t_winsetup.py. The end-to-end test needs root and loop devices; it builds a small
FAKE Windows image (empty hives, dummy boot files), so it proves the Linux side only, not booting."""
import contextlib
import hashlib
import importlib.util
import os
import shutil
import struct
import subprocess
import xml.dom.minidom

import pytest

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
SPEC = importlib.util.spec_from_file_location("ws", os.path.join(HERE, "..", "w4t_winsetup.py"))
ws = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(ws)
BUILD = os.path.join(REPO, "build", "HAC-001")
SD_INF = os.path.join(BUILD, "drivers", "Switch-Sd", "nvtsdhc.inf")


def empty_hive(path):
    """Smallest valid registry hive: header + one hbin with a root key and its security record."""
    def cell(data):
        size = (len(data) + 4 + 7) & ~7
        return struct.pack("<i", -size) + data.ljust(size - 4, b"\0")

    root_off, sk_off = 0x20, None
    name = b"ROOT"

    def nk(sk):
        return (b"nk" + struct.pack("<H", 0x2C) + bytes(8) + struct.pack("<I", 0) + struct.pack("<I", 0)
                + struct.pack("<II", 0, 0) + struct.pack("<II", 0xFFFFFFFF, 0xFFFFFFFF)
                + struct.pack("<II", 0, 0xFFFFFFFF) + struct.pack("<II", sk, 0xFFFFFFFF)
                + struct.pack("<IIII", 0, 0, 0, 0) + bytes(4) + struct.pack("<HH", len(name), 0) + name)

    sk_off = root_off + len(cell(nk(0)))
    sd = struct.pack("<BBHIIII", 1, 0, 0x8000, 0, 0, 0, 0)
    sk = b"sk" + bytes(2) + struct.pack("<IIII", sk_off, sk_off, 1, len(sd)) + sd
    body = cell(nk(sk_off)) + cell(sk)
    free = 4096 - 32 - len(body)
    hbin = b"hbin" + struct.pack("<II", 0, 4096) + bytes(20) + body + struct.pack("<i", free) + bytes(free - 4)
    header = bytearray(4096)
    header[:4] = b"regf"
    struct.pack_into("<IIQIIII", header, 4, 1, 1, 0, 1, 3, 0, 1)
    struct.pack_into("<III", header, 36, root_off, 4096, 1)
    checksum = 0
    for (word,) in struct.iter_unpack("<I", bytes(header[:508])):
        checksum ^= word
    struct.pack_into("<I", header, 508, checksum)
    with open(path, "wb") as f:
        f.write(bytes(header) + hbin)


def u32(value):
    return struct.unpack("<I", value[1])[0]


def test_inf_is_parsed():
    drv = ws.parse_inf(SD_INF)
    assert drv["service"] == "nvtsdhc"
    assert drv["ids"] == ["ACPI\\NVDA0101"]
    assert drv["boot_flags"] == 8 and drv["group"] == "System Bus Extender"
    assert [n for n, _ in drv["params"]] == ["SdCmdFlags", "SdAppCmdFlags"]
    assert drv["params"][1][1][:4] == bytes([6, 1, 13, 1])


def test_bcd_device_matches_upstream_template():
    spec = importlib.util.spec_from_file_location(
        "bcdlib", os.path.join(REPO, "drivers/t214-aula/upstream-src/desktop/bcdlib.py"))
    upstream = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(upstream)
    assert ws.bcd_device(4321 * ws.MIB, 0x1234ABCD) == upstream.device(4321, 0x1234ABCD)


def test_certificate_blob():
    der = open(os.path.join(BUILD, "SwitchWOA-Test.cer"), "rb").read()
    thumb, blob = ws.certificate_blob(der)
    assert thumb == hashlib.sha1(der).hexdigest().upper()
    assert blob.endswith(der) and struct.unpack_from("<III", blob) == (3, 1, 20)
    with pytest.raises(ws.SetupError):
        ws.certificate_blob(b"junk")


def test_registry_and_bcd(tmp_path):
    system = str(tmp_path / "SYSTEM")
    empty_hive(system)
    hive = ws.Hive(system)
    hive.set("Select", "Current", ws.dword(1))
    hive.set("ControlSet001\\Services\\sdbus", "Start", ws.dword(3))
    hive.set("ControlSet001\\Services\\sdbus", "Keep", ws.dword(7))
    ws.register_boot_driver(hive, ws.parse_inf(SD_INF))
    hive.save()
    hive = ws.Hive(system)
    assert u32(hive.get("ControlSet001\\Services\\nvtsdhc", "Start")) == 0
    assert u32(hive.get("ControlSet001\\Services\\sdbus", "Start")) == 0
    assert u32(hive.get("ControlSet001\\Services\\sdbus", "Keep")) == 7
    assert hive.get("DriverDatabase\\DeviceIds\\ACPI\\NVDA0101", "nvtsdhc.inf")
    version = hive.get("DriverDatabase\\DriverPackages\\nvtsdhc.inf_arm64_0000000000000000", "Version")[1]
    assert len(version) == 48 and version[2] == 12

    bcd = str(tmp_path / "BCD")
    empty_hive(bcd)
    ws.write_bcd(bcd, 0xAE420040, 100 * ws.MIB, ws.MIB, "ja-JP", ws.WINX_PREFIX)
    hive = ws.Hive(bcd)
    path = hive.get(f"Objects\\{ws.BOOTMGR}\\Elements\\12000002", "Element")[1].decode("utf-16-le")
    assert path == "\\switchroot\\winx\\windows\\EFI\\Microsoft\\Boot\\bootmgfw.efi\0"
    assert u32(hive.get("Description", "TreatAsSystem")) == 1


def test_first_boot_files():
    text = ws.firstboot_cmd(["Switch-Stage1\\tegra210gpio.inf"])
    assert "\r\n" in text and "pnputil /add-driver" in text
    xml.dom.minidom.parseString(ws.UNATTEND)


def test_driver_order():
    _, infs, _ = ws.find_drivers(BUILD, set(ws.SKIP_DRIVERS))
    stems = [os.path.basename(i)[:-4] for i in infs]
    assert stems[:3] == ["tegra210gpio", "tegra210i2c", "nvtsdhc"]
    assert "switchwprobe" not in stems


def sh(*cmd):
    return subprocess.run(cmd, check=True, capture_output=True, text=True).stdout.strip()


def fake_wim(tmp_path, build="22631"):
    tree = tmp_path / "tree"
    for d in ("Windows/System32/config", "Windows/System32/drivers", "Windows/Boot/EFI/ja-JP",
              "Windows/Boot/Fonts"):
        (tree / d).mkdir(parents=True, exist_ok=True)
    for name in ("SYSTEM", "SOFTWARE", "BCD-Template"):
        empty_hive(str(tree / "Windows/System32/config" / name))
    (tree / "Windows/Boot/EFI/bootmgfw.efi").write_bytes(b"MZfake")
    (tree / "Windows/Boot/EFI/ja-JP/bootmgfw.efi.mui").write_bytes(b"MZmui")
    (tree / "Windows/Boot/Fonts/font.ttf").write_bytes(b"font")
    wim = str(tmp_path / f"fake{build}.wim")
    sh("wimlib-imagex", "capture", str(tree), wim, "fake")
    sh("wimlib-imagex", "info", wim, "1", "--image-property", "WINDOWS/ARCH=12",
       "--image-property", f"WINDOWS/VERSION/BUILD={build}")
    return wim


has_vfat = "vfat" in open("/proc/filesystems").read()

needs_root = pytest.mark.skipif(os.geteuid() != 0 or not os.path.exists("/dev/loop-control")
                                or not shutil.which("sfdisk"), reason="needs root and loop devices")


@needs_root
def test_end_to_end(tmp_path, monkeypatch):
    """One loop device per partition (offset/sizelimit), so it also works where the kernel does not
    scan partition tables. Only partition_info (the sysfs lookup) is replaced."""
    image = str(tmp_path / "sd.img")
    with open(image, "wb") as f:
        f.truncate(700 * ws.MIB)
    subprocess.run(["sfdisk", image], check=True, capture_output=True, text=True, input=
                   "label: dos\nlabel-id: 0xae420040\n"
                   "start=2048, size=200MiB, type=c\nsize=400MiB, type=7\n")
    table = [(1, ws.MIB, 200 * ws.MIB), (2, 201 * ws.MIB, 400 * ws.MIB)]
    loops, info = [], {}
    try:
        for number, offset, size in table:
            dev = sh("losetup", "-f", "--show", "-o", str(offset), "--sizelimit", str(size), image)
            loops.append(dev)
            info[dev] = {"dev": dev, "name": os.path.basename(dev), "disk": image,
                         "number": number, "offset": offset, "size": size}
        monkeypatch.setattr(ws, "partition_info", lambda d: info[d])
        esp, win = loops
        # the test kernel may have no vfat: then a plain directory stands in for the mounted ESP
        real_mounted, esp_dir = ws.mounted, tmp_path / "esp"
        esp_dir.mkdir()

        @contextlib.contextmanager
        def mounted(dev, fstype):
            if fstype == "vfat" and not has_vfat:
                yield str(esp_dir)
            else:
                with real_mounted(dev, fstype) as point:
                    yield point

        monkeypatch.setattr(ws, "mounted", mounted)
        sh("mkfs.vfat", "-F", "32", esp)
        args = ["--wim", fake_wim(tmp_path), "--index", "1", "--windows", win, "--esp", esp,
                "--drivers", BUILD, "--set-active"]
        before = open(image, "rb").read(512)
        assert ws.main(args + ["--check"]) == 0
        assert open(image, "rb").read(512) == before
        assert ws.main(args + ["--yes"]) == 0
        assert ws.read_mbr(image)["active"] == [True, False, False, False]

        with ws.mounted(win, "ntfs") as mnt:
            assert os.path.getsize(ws.ipath(mnt, "Windows/System32/drivers/nvtsdhc.sys")) > 1000
            assert os.path.isfile(ws.ipath(mnt, "W4T/Drivers/Switch-Sd/nvtsdhc.cat"))
            assert os.path.isfile(ws.ipath(mnt, "Windows/Panther/unattend.xml"))
            soft = ws.Hive(ws.ipath(mnt, "Windows/System32/config/SOFTWARE"))
            der = open(os.path.join(BUILD, "SwitchWOA-Test.cer"), "rb").read()
            thumb = hashlib.sha1(der).hexdigest().upper()
            for store in ("ROOT", "TrustedPublisher"):
                assert soft.get(f"Microsoft\\SystemCertificates\\{store}\\Certificates\\{thumb}", "Blob")
            hive = ws.Hive(ws.ipath(mnt, "Windows/System32/config/SYSTEM"))
            assert u32(hive.get("ControlSet001\\Services\\nvtsdhc", "Start")) == 0
        with open(win, "rb") as f:      # NTFS boot sector "hidden sectors" = partition start
            assert struct.unpack_from("<I", f.read(512), 0x1C)[0] == 201 * ws.MIB // 512
        with ws.mounted(esp, "vfat") as mnt:
            for prefix in ("", ws.WINX_PREFIX + "/"):
                hive = ws.Hive(ws.ipath(mnt, prefix + "EFI/Microsoft/Boot/BCD"))
                device = hive.get(f"Objects\\{ws.LOADER}\\Elements\\11000001", "Element")[1]
                offset = ws.partition_info(win)["offset"]
                assert struct.unpack_from("<Q", device, 32)[0] == offset
                assert struct.unpack_from("<I", device, 56)[0] == 0xAE420040
            assert os.path.isfile(ws.ipath(mnt, ws.WINX_PREFIX + "/EFI/BOOT/BOOTAA64.EFI"))
        # with the hekate partition (a directory here) and the UEFI
        card = tmp_path / "card"
        (card / "bootloader").mkdir(parents=True)
        uefi = tmp_path / "bl.bin"
        uefi.write_bytes(b"U" * 5000)
        extra = ["--hekate", str(card), "--bl33", str(uefi), "--bl31", str(uefi)]
        assert ws.main(args + extra + ["--yes"]) == 0
        assert (card / "switchroot/switchwoa/bl33.bin").read_bytes() == b"U" * 5000
        assert b"[Windows (SwitchWOA)]" in (card / "bootloader/hekate_ipl.ini").read_bytes()
        with pytest.raises(ws.SetupError, match="go together"):
            ws.main(args + ["--bl33", str(uefi), "--check"])
        # run again: existing boot files are backed up
        assert ws.main(args + ["--yes"]) == 0
        with ws.mounted(esp, "vfat") as mnt:
            assert os.path.isfile(ws.ipath(mnt, "EFI/Microsoft/Boot/BCD.w4t-bak"))

        # refusals
        with ws.mounted(win, "ntfs"):
            with pytest.raises(ws.SetupError, match="in use"):
                ws.main(args + ["--check"])
        with pytest.raises(ws.SetupError, match="24H2"):
            ws.main(["--wim", fake_wim(tmp_path, "26100")] + args[2:] + ["--check"])
        swapped = list(args)
        swapped[5], swapped[7] = esp, win
        with pytest.raises(ws.SetupError, match="0x07"):
            ws.main(swapped + ["--check"])
    finally:
        for dev in loops:
            subprocess.run(["losetup", "-d", dev])
