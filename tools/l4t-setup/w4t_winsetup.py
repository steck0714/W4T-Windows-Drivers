#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Install Windows 11 ARM64 to the SD card of a Switch (Erista) from L4T Ubuntu.

    sudo python3 -I w4t_winsetup.py --wim install.wim --index 1 \
        --windows /dev/mmcblk0p3 --esp /dev/mmcblk0p2 --drivers ../../build/HAC-001

Without --yes it only checks and prints the plan, then asks before writing.
The Windows partition is FORMATTED. The ESP is not formatted; files are added to it and an
existing BCD is saved as BCD.w4t-bak. Partitions are never created, moved or resized.

BCD layout: after drivers/t214-aula/upstream-src/desktop/{bcdlib.py,make_bcd64.sh}
(DanilKhmyrov/windows-switch, GPL-2.0).
Offline boot driver registration (DriverDatabase): the key layout follows virt-v2v
(libguestfs-common mlcustomize/inject_virtio_win.ml), re-implemented here for ACPI IDs.
"""
import argparse
import contextlib
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import uuid

MIB = 1048576
SECTOR = 512
LOADER = "{7619dcc9-fafe-11d9-b411-000476eba25f}"
BOOTMGR = "{9dea862c-5cdd-4e70-acc1-f32b344d4795}"
LOADER_SETTINGS = "{6efb52bf-1766-41db-a6b3-0ee5eff72bd7}"
WINX_PREFIX = "switchroot/winx/windows"
BOOT_SERVICES = ("sdbus", "sdstor")        # set to Start=0 when the image has them
SKIP_DRIVERS = ("Switch-Stage0", "Switch-UsbDiag", "Switch-Wifi-Probe")
DRIVER_ORDER = ("tegra210gpio", "tegra210i2c", "nvtsdhc")

REG_SZ, REG_EXPAND_SZ, REG_BINARY, REG_DWORD, REG_MULTI_SZ = 1, 2, 3, 4, 7


class SetupError(Exception):
    pass


def run(*cmd):
    print("+ " + " ".join(cmd), flush=True)
    subprocess.run(cmd, check=True)


# --------------------------------------------------------------------------- registry (hivex)

def sz(text, kind=REG_SZ):
    return kind, (text + "\0").encode("utf-16-le")


def dword(value):
    return REG_DWORD, struct.pack("<I", value)


def binary(value):
    return REG_BINARY, bytes(value)


def multi(items):
    return REG_MULTI_SZ, ("".join(i + "\0" for i in items) + "\0").encode("utf-16-le")


class Hive:
    """Thin wrapper over python3-hivex: create keys on demand, set one value at a time."""

    def __init__(self, path):
        import hivex  # apt: python3-hivex
        self.h = hivex.Hivex(path, write=True)

    def find(self, path):
        node = self.h.root()
        for name in path.split("\\"):
            node = self.h.node_get_child(node, name)
            if not node:
                return None
        return node

    def key(self, path):
        node = self.h.root()
        for name in path.split("\\"):
            child = self.h.node_get_child(node, name)
            node = child or self.h.node_add_child(node, name)
        return node

    def set(self, path, name, value):
        kind, data = value
        self.h.node_set_value(self.key(path), {"key": name, "t": kind, "value": data})

    def get(self, path, name):
        """(type, bytes) or None."""
        node = self.find(path)
        if node is None:
            return None
        for val in self.h.node_values(node):
            if self.h.value_key(val).lower() == name.lower():
                return self.h.value_value(val)
        return None

    def save(self):
        self.h.commit(None)


# --------------------------------------------------------------------------- INF / certificate

def read_text(path):
    raw = open(path, "rb").read()
    if raw[:2] in (b"\xff\xfe", b"\xfe\xff"):
        return raw.decode("utf-16")
    return raw.decode("utf-8-sig", errors="replace")


def parse_inf(path):
    """Only what the offline registration of a boot-start driver needs."""
    sections, name = {}, None
    for line in read_text(path).splitlines():
        line = line.split(";", 1)[0].strip()
        if not line:
            continue
        if line.startswith("[") and line.endswith("]"):
            name = line[1:-1].strip().lower()
            sections.setdefault(name, [])
        elif name:
            sections[name].append(line)

    def pairs(section):
        out = {}
        for line in sections.get(section.lower(), []):
            if "=" in line:
                k, v = line.split("=", 1)
                out[k.strip().lower()] = v.strip()
        return out

    strings = {k: v.strip('"') for k, v in pairs("strings").items()}

    def expand(value):
        return re.sub(r"%([^%]+)%", lambda m: strings.get(m.group(1).lower(), m.group(0)), value).strip('"')

    ids = sorted(set(re.findall(r"ACPI\\[A-Za-z0-9_]+", read_text(path))))
    add = None
    for lines in sections.values():
        for line in lines:
            if line.lower().startswith("addservice"):
                fields = [f.strip() for f in line.split("=", 1)[1].split(",")]
                add = (fields[0], fields[2])
    if not ids or not add:
        raise SetupError(f"{path}: no ACPI hardware ID or AddService line")
    service, install = add
    inst = pairs(install)
    params = []
    for reg_section in inst.get("addreg", "").split(","):
        for line in sections.get(reg_section.strip().lower(), []):
            f = [x.strip() for x in line.split(",")]
            if len(f) > 4 and f[0].upper() == "HKR" and f[1].lower() == "parameters" and f[3] == "1":
                params.append((f[2], bytes(int(x, 16) for x in f[4:])))
            else:
                raise SetupError(f"{path}: unsupported AddReg line for the service: {line}")
    return {
        "inf": os.path.basename(path).lower(),
        "service": service,
        "ids": ids,
        "class_guid": pairs("version")["classguid"],
        "display": expand(inst.get("displayname", service)),
        "group": expand(inst.get("loadordergroup", "")),
        "boot_flags": int(inst["bootflags"], 0) if "bootflags" in inst else None,
        "error_control": int(inst.get("errorcontrol", "1"), 0),
        "params": params,
    }


def current_control_set(hive):
    value = hive.get("Select", "Current") or hive.get("Select", "Default")
    number = struct.unpack("<I", value[1])[0] if value else 1
    return f"ControlSet{number:03d}"


def register_boot_driver(hive, drv):
    """Service key + DriverDatabase entries, so PnP binds the driver to its ACPI node on first boot."""
    ccs = current_control_set(hive)
    service = f"{ccs}\\Services\\{drv['service']}"
    hive.set(service, "Type", dword(1))
    hive.set(service, "Start", dword(0))
    hive.set(service, "ErrorControl", dword(drv["error_control"]))
    hive.set(service, "ImagePath", sz(f"system32\\drivers\\{drv['service']}.sys", REG_EXPAND_SZ))
    hive.set(service, "DisplayName", sz(drv["display"]))
    if drv["group"]:
        hive.set(service, "Group", sz(drv["group"]))
    if drv["boot_flags"] is not None:
        hive.set(service, "BootFlags", dword(drv["boot_flags"]))
    for name, data in drv["params"]:
        hive.set(f"{service}\\Parameters", name, binary(data))

    label = f"{drv['inf']}_arm64_0000000000000000"
    config = f"{drv['service']}_conf"
    inf_key = f"DriverDatabase\\DriverInfFiles\\{drv['inf']}"
    hive.set(inf_key, "", multi([label]))
    hive.set(inf_key, "Active", sz(label))
    hive.set(inf_key, "Configurations", multi([config]))
    package = f"DriverDatabase\\DriverPackages\\{label}"
    # byte 2 = processor architecture (12 = ARM64), then the class GUID
    version = b"\x00\xff\x0c\x00" + bytes(4) + uuid.UUID(drv["class_guid"]).bytes_le + bytes(24)
    hive.set(package, "Version", binary(version))
    hive.set(f"{package}\\Configurations\\{config}", "ConfigFlags", dword(0))
    hive.set(f"{package}\\Configurations\\{config}", "Service", sz(drv["service"]))
    for hwid in drv["ids"]:
        hive.set(f"DriverDatabase\\DeviceIds\\{hwid}", drv["inf"], binary(b"\x01\xff\x00\x00"))
        hive.set(f"{package}\\Descriptors\\{hwid}", "Configuration", sz(config))

    for name in BOOT_SERVICES:
        if hive.find(f"{ccs}\\Services\\{name}") is not None:
            hive.set(f"{ccs}\\Services\\{name}", "Start", dword(0))


def certificate_blob(data):
    """Registry 'Blob' of a certificate store entry: (property id, 1, length, data) records."""
    if data.lstrip().startswith(b"-----BEGIN"):
        import base64
        body = data.split(b"-----BEGIN CERTIFICATE-----")[1].split(b"-----END")[0]
        data = base64.b64decode(b"".join(body.split()))
    if data[:1] != b"\x30":
        raise SetupError("not a public certificate (DER or PEM .cer)")
    thumb = hashlib.sha1(data).digest()
    blob = b"".join(struct.pack("<III", prop, 1, len(v)) + v for prop, v in ((3, thumb), (32, data)))
    return thumb.hex().upper(), blob


def trust_certificate(hive, cer_bytes):
    thumb, blob = certificate_blob(cer_bytes)
    for store in ("ROOT", "TrustedPublisher"):
        hive.set(f"Microsoft\\SystemCertificates\\{store}\\Certificates\\{thumb}", "Blob", binary(blob))
    return thumb


# --------------------------------------------------------------------------- BCD

def bcd_device(offset_bytes, signature):
    """BCD 'partition on an MBR disk' device element."""
    data = bytearray(88)
    struct.pack_into("<I", data, 16, 6)
    struct.pack_into("<I", data, 24, 0x48)
    struct.pack_into("<Q", data, 32, offset_bytes)
    struct.pack_into("<I", data, 52, 1)
    struct.pack_into("<I", data, 56, signature)
    return bytes(data)


def write_bcd(path, signature, os_offset, esp_offset, locale, prefix=""):
    hive = Hive(path)

    def element(obj, code, value):
        hive.set(f"Objects\\{obj}\\Elements\\{code}", "Element", value)

    def qword(value):
        return binary(struct.pack("<Q", value))

    # without these the kernel does not treat the store as the system store (bcdedit fails)
    hive.set("Description", "System", dword(1))
    hive.set("Description", "TreatAsSystem", dword(1))
    hive.set(f"Objects\\{BOOTMGR}\\Description", "Type", dword(0x10100002))
    element(BOOTMGR, "11000001", binary(bcd_device(esp_offset, signature)))
    base = "\\" + prefix.replace("/", "\\") if prefix else ""
    element(BOOTMGR, "12000002", sz(base + "\\EFI\\Microsoft\\Boot\\bootmgfw.efi"))
    element(BOOTMGR, "23000003", sz(LOADER))
    element(BOOTMGR, "24000001", multi([LOADER]))
    element(BOOTMGR, "16000049", binary(b"\x01"))
    element(BOOTMGR, "25000004", qword(5))
    hive.set(f"Objects\\{LOADER}\\Description", "Type", dword(0x10200003))
    for code in ("11000001", "21000001"):
        element(LOADER, code, binary(bcd_device(os_offset, signature)))
    element(LOADER, "12000002", sz("\\windows\\system32\\winload.efi"))
    element(LOADER, "12000004", sz("Windows 11 ARM64"))
    element(LOADER, "12000005", sz(locale))
    element(LOADER, "14000006", multi([LOADER_SETTINGS]))
    element(LOADER, "22000002", sz("\\windows"))
    for code, value in (("16000010", binary(b"\x00")), ("16000048", binary(b"\x01")),
                        ("16000049", binary(b"\x01")), ("16000060", binary(b"\x01")),
                        ("17000077", binary(bytes([0x75, 0, 0, 0x15, 0, 0, 0, 0]))),
                        ("25000020", qword(3)), ("250000c2", qword(1)),
                        ("26000022", binary(b"\x00"))):
        element(LOADER, code, value)
    hive.save()


# --------------------------------------------------------------------------- disks

def sysfs(name, attr):
    with open(f"/sys/class/block/{name}/{attr}") as f:
        return f.read().strip()


def partition_info(dev):
    name = os.path.basename(os.path.realpath(dev))
    if not os.path.exists(f"/sys/class/block/{name}/partition"):
        raise SetupError(f"{dev} is not a partition")
    disk = os.path.basename(os.path.dirname(os.path.realpath(f"/sys/class/block/{name}")))
    return {"dev": f"/dev/{name}", "name": name, "disk": f"/dev/{disk}",
            "number": int(sysfs(name, "partition")),
            "offset": int(sysfs(name, "start")) * SECTOR,     # sysfs counts 512-byte units
            "size": int(sysfs(name, "size")) * SECTOR}


def mounted_devices():
    """major:minor of every mounted (or swap) block device, independent of the /dev name used."""
    found = {}
    with open("/proc/self/mountinfo") as f:
        for line in f:
            fields = line.split()
            found[fields[2]] = fields[4]
    with open("/proc/swaps") as f:
        for line in f.readlines()[1:]:
            path = line.split()[0]
            if os.path.exists(path):
                st = os.stat(path)
                found[f"{os.major(st.st_rdev)}:{os.minor(st.st_rdev)}"] = "swap"
    return found


def read_mbr(disk):
    with open(disk, "rb") as f:
        mbr = f.read(SECTOR)
    if mbr[510:512] != b"\x55\xaa":
        raise SystemExit(f"{disk}: no MBR")
    types = [mbr[446 + 16 * i + 4] for i in range(4)]
    if 0xEE in types:
        raise SetupError(f"{disk} is GPT. Only MBR cards are supported (the BCD written here refers to MBR).")
    signature = struct.unpack_from("<I", mbr, 440)[0]
    if not signature:
        raise SetupError(f"{disk}: the MBR disk signature is 0. Windows would replace it and the BCD would break.")
    return {"signature": signature, "types": types,
            "active": [mbr[446 + 16 * i] == 0x80 for i in range(4)]}


def check_partitions(windows, esp):
    win, boot = partition_info(windows), partition_info(esp)
    if win["name"] == boot["name"]:
        raise SetupError("--windows and --esp are the same partition")
    if win["disk"] != boot["disk"]:
        raise SetupError("--windows and --esp must be on the same disk (the SD card)")
    if win["number"] > 4 or boot["number"] > 4:
        raise SetupError("only primary partitions (1-4) are supported")
    mounts = mounted_devices()
    for part in (win, boot):
        number = sysfs(part["name"], "dev")
        if number in mounts:
            raise SetupError(f"{part['dev']} is in use ({mounts[number]}). Unmount it first.")
    if win["size"] < 20 * 1024 * MIB:
        print(f"WARNING: the Windows partition is only {win['size'] // MIB} MiB; setup may run out of space.")
    mbr = read_mbr(win["disk"])
    if mbr["types"][win["number"] - 1] != 0x07:
        raise SetupError(f"{win['dev']}: MBR type is {mbr['types'][win['number'] - 1]:#04x}, needs 0x07 (NTFS). "
                         "Not changed here, so that a wrong device name cannot destroy another system.")
    if mbr["types"][boot["number"] - 1] not in (0x0B, 0x0C):
        raise SetupError(f"{boot['dev']}: the boot partition must be FAT32 with MBR type 0x0C.")
    return win, boot, mbr


def set_active(disk, number):
    with open(disk, "r+b") as f:
        for i in range(4):
            f.seek(446 + 16 * i)
            f.write(b"\x80" if i == number - 1 else b"\x00")
        f.flush()
        os.fsync(f.fileno())


@contextlib.contextmanager
def mounted(dev, fstype):
    point = tempfile.mkdtemp(prefix="w4t-")
    run("mount.ntfs-3g" if fstype == "ntfs" else "mount", *([] if fstype == "ntfs" else ["-t", fstype]), dev, point)
    try:
        yield point
    finally:
        run("umount", point)
        os.rmdir(point)


def ipath(root, rel, must=True):
    """Case-insensitive lookup (ntfs-3g is case-sensitive)."""
    path = root
    for name in rel.split("/"):
        hit = None
        if os.path.isdir(path):
            hit = next((e for e in os.listdir(path) if e.lower() == name.lower()), None)
        if hit is None:
            if must:
                raise SetupError(f"missing in the image: {rel}")
            hit = name
        path = os.path.join(path, hit)
    return path


# --------------------------------------------------------------------------- steps

def check_image(wim, index, allow_new):
    info = subprocess.run(["wimlib-imagex", "info", wim, str(index)], check=True,
                          capture_output=True, text=True).stdout

    def field(name):
        m = re.search(rf"^{name}:\s*(\S+)", info, re.M)
        return m.group(1) if m else None

    arch, build = field("Architecture"), field("Build")
    if arch != "ARM64":
        raise SetupError(f"image {index} is {arch or 'of unknown architecture'}, needs ARM64")
    if not build:
        raise SetupError("cannot read the Windows build number of the image")
    if int(build) >= 26100 and not allow_new:
        raise SetupError(f"build {build} (24H2+) does not boot on the Cortex-A57 without atomics emulation. "
                         "Use 22631 or older, or pass --allow-24h2.")
    return int(build)


def find_drivers(folder, skip):
    """(directory that holds the packages, inf files in install order, certificate)."""
    root = os.path.join(folder, "drivers") if os.path.isdir(os.path.join(folder, "drivers")) else folder
    cer = os.path.join(folder, "SwitchWOA-Test.cer")
    if not os.path.isfile(cer):
        raise SetupError(f"{cer} not found (give build/HAC-001)")
    infs = []
    for name in sorted(os.listdir(root)):
        sub = os.path.join(root, name)
        if name in skip or not os.path.isdir(sub):
            continue
        infs += [os.path.join(sub, f) for f in sorted(os.listdir(sub)) if f.lower().endswith(".inf")]

    def rank(path):
        stem = os.path.basename(path)[:-4].lower()
        return (DRIVER_ORDER.index(stem) if stem in DRIVER_ORDER else len(DRIVER_ORDER), stem)

    infs.sort(key=rank)
    sd = [p for p in infs if os.path.basename(p).lower() == "nvtsdhc.inf"]
    if not sd or not os.path.isfile(sd[0][:-4] + ".sys"):
        raise SetupError("nvtsdhc.inf / nvtsdhc.sys not found: Windows could not read the SD card at boot")
    return root, infs, cer


def firstboot_cmd(relative_infs):
    lines = ["@echo off", "rem written by w4t_winsetup.py; runs once in the specialize pass",
             'set "LOG=%SystemDrive%\\W4T\\firstboot.log"']
    for rel in relative_infs:
        lines.append(f'pnputil /add-driver "%SystemDrive%\\W4T\\Drivers\\{rel}" /install >>"%LOG%" 2>&1')
    lines.append("exit /b 0")
    return "\r\n".join(lines) + "\r\n"


UNATTEND = """<?xml version="1.0" encoding="utf-8"?>
<unattend xmlns="urn:schemas-microsoft-com:unattend">
  <settings pass="specialize">
    <component name="Microsoft-Windows-Deployment" processorArchitecture="arm64"
        publicKeyToken="31bf3856ad364e35" language="neutral" versionScope="nonSxS"
        xmlns:wcm="http://schemas.microsoft.com/WMIConfig/2002/State">
      <RunSynchronous>
        <RunSynchronousCommand wcm:action="add">
          <Order>1</Order>
          <Path>cmd.exe /c %SystemDrive%\\W4T\\firstboot.cmd</Path>
        </RunSynchronousCommand>
      </RunSynchronous>
    </component>
  </settings>
</unattend>
"""


def prepare_windows(mnt, drivers_root, infs, cer):
    """Drivers, certificate and first-boot script inside the applied Windows."""
    sd_inf = next(p for p in infs if os.path.basename(p).lower() == "nvtsdhc.inf")
    drv = parse_inf(sd_inf)
    shutil.copyfile(sd_inf[:-4] + ".sys", os.path.join(ipath(mnt, "Windows/System32/drivers"), "nvtsdhc.sys"))

    hive = Hive(ipath(mnt, "Windows/System32/config/SYSTEM"))
    register_boot_driver(hive, drv)
    hive.save()
    hive = Hive(ipath(mnt, "Windows/System32/config/SOFTWARE"))
    thumb = trust_certificate(hive, open(cer, "rb").read())
    hive.save()
    print(f"certificate {thumb} trusted; {drv['service']} registered as a boot driver for {', '.join(drv['ids'])}")

    relative = []
    for inf in infs:
        rel = os.path.relpath(os.path.dirname(inf), drivers_root)
        target = os.path.join(mnt, "W4T", "Drivers", rel)
        if not os.path.isdir(target):
            shutil.copytree(os.path.dirname(inf), target)
        relative.append(f"{rel}\\{os.path.basename(inf)}")
    with open(os.path.join(mnt, "W4T", "firstboot.cmd"), "w", newline="") as f:
        f.write(firstboot_cmd(relative))

    panther = ipath(mnt, "Windows/Panther", must=False)
    os.makedirs(panther, exist_ok=True)
    answer = ipath(panther, "unattend.xml", must=False)
    if os.path.exists(answer):
        print("NOTE: the image already has Panther\\unattend.xml; it is kept. "
              "Run W4T\\firstboot.cmd as administrator after setup.")
    else:
        with open(answer, "w") as f:
            f.write(UNATTEND)


HEKATE_PREFIX = "switchroot/switchwoa"
HEKATE_ENTRY = ["[Windows (SwitchWOA)]", "l4t=1", f"boot_prefixes={HEKATE_PREFIX}/", "id=SWOAHKT"]


def find_bl31(hekate_dir, explicit):
    """The user's own bl31.bin: given, already next to the Windows entry, or the one of their L4T Ubuntu."""
    if explicit:
        return explicit
    for rel in (f"{HEKATE_PREFIX}/bl31.bin", "switchroot/ubuntu/bl31.bin"):
        path = ipath(hekate_dir, rel, must=False)
        if os.path.isfile(path):
            return path
    raise SetupError("no bl31.bin found on the hekate partition; give --bl31")


def check_uefi_files(bl33, bl31):
    for label, path in (("bl33", bl33), ("bl31", bl31)):
        if not os.path.isfile(path) or os.path.getsize(path) < 4096:
            raise SetupError(f"{label}: {path} is missing or too small")


def install_hekate(hekate_dir, bl33, bl31):
    """Puts bl31/bl33 on the FAT partition hekate reads and adds one menu entry. Old files are kept."""
    if not os.path.isdir(ipath(hekate_dir, "bootloader", must=False)):
        raise SetupError(f"{hekate_dir}: no bootloader folder, this is not the hekate partition")
    target = ipath(hekate_dir, HEKATE_PREFIX, must=False)
    os.makedirs(target, exist_ok=True)
    for name, source in (("bl33.bin", bl33), ("bl31.bin", bl31)):
        dest = ipath(target, name, must=False)
        if os.path.exists(dest) and os.path.samefile(source, dest):
            continue
        backup_once(dest)
        shutil.copyfile(source, dest)
    ini = ipath(hekate_dir, "bootloader/hekate_ipl.ini", must=False)
    old = open(ini, "rb").read() if os.path.exists(ini) else b""
    if f"boot_prefixes={HEKATE_PREFIX}/".encode() in old.lower():
        print("hekate_ipl.ini already has the entry")
        return
    backup_once(ini)
    newline = b"\r\n" if b"\r\n" in old or not old else b"\n"
    gap = (b"" if not old or old.endswith(b"\n") else newline) + (newline if old else b"")
    with open(ini, "wb") as f:
        f.write(old + gap + newline.join(x.encode() for x in HEKATE_ENTRY) + newline)


@contextlib.contextmanager
def hekate_directory(where):
    """A directory is used as it is; an unmounted FAT partition is mounted for the duration."""
    if os.path.isdir(where):
        yield where
    else:
        with mounted(where, "vfat") as point:
            yield point


def fetch_firmware(fwfetch, win_mnt, search, out_dir, download):
    """Firmware we may not ship, taken from the user's own card / official downloads, into the new Windows."""
    drivers = ipath(win_mnt, "Windows/System32/drivers")
    cmd = [fwfetch, "--profile", "erista", "--out-dir", out_dir,
           "--deploy-drivers", drivers, "--deploy-gpu", os.path.join(drivers, "TegraGpu")]
    for root in search:
        cmd += ["--search-root", root]
    if download:
        cmd.append("--download")
    print("+ " + " ".join(cmd), flush=True)
    code = subprocess.run(cmd).returncode
    if code == 2:
        print("WARNING: some firmware was not found (see the MISS lines above).")
    elif code:
        print(f"WARNING: fwfetch failed ({code}); Windows is installed without firmware.")


def backup_once(path):
    if os.path.exists(path) and not os.path.exists(path + ".w4t-bak"):
        shutil.copyfile(path, path + ".w4t-bak")


def install_boot_files(win_mnt, esp_mnt, signature, os_offset, esp_offset, locale, winx_layout):
    loader = ipath(win_mnt, "Windows/Boot/EFI/bootmgfw.efi")
    template = ipath(win_mnt, "Windows/System32/config/BCD-Template")
    for prefix in [""] + ([WINX_PREFIX] if winx_layout else []):
        base = ipath(esp_mnt, prefix, must=False) if prefix else esp_mnt
        boot = ipath(base, "EFI/Microsoft/Boot", must=False)
        os.makedirs(boot, exist_ok=True)
        for name in ("bootmgfw.efi", "BCD"):
            backup_once(ipath(boot, name, must=False))
        shutil.copyfile(loader, ipath(boot, "bootmgfw.efi", must=False))
        for extra in ("Windows/Boot/Fonts", f"Windows/Boot/EFI/{locale}", "Windows/Boot/Resources"):
            source = ipath(win_mnt, extra, must=False)
            if os.path.isdir(source):
                name = "Fonts" if extra.endswith("Fonts") else (
                    "Resources" if extra.endswith("Resources") else locale)
                shutil.copytree(source, ipath(boot, name, must=False), dirs_exist_ok=True,
                                copy_function=shutil.copyfile)
        stl = ipath(win_mnt, "Windows/Boot/EFI/boot.stl", must=False)
        if os.path.isfile(stl):
            shutil.copyfile(stl, ipath(boot, "boot.stl", must=False))
        # build the BCD outside the FAT volume: hivex rewrites the whole file
        with tempfile.TemporaryDirectory() as tmp:
            work = os.path.join(tmp, "BCD")
            shutil.copyfile(template, work)
            write_bcd(work, signature, os_offset, esp_offset, locale, prefix)
            shutil.copyfile(work, ipath(boot, "BCD", must=False))
        if prefix:
            fallback = ipath(base, "EFI/BOOT/BOOTAA64.EFI", must=False)
            os.makedirs(os.path.dirname(fallback), exist_ok=True)
            backup_once(fallback)
            shutil.copyfile(loader, fallback)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--wim", required=True, help="ARM64 install.wim or install.esd")
    ap.add_argument("--index", type=int, required=True, help="edition number (wimlib-imagex info FILE)")
    ap.add_argument("--windows", required=True, help="partition to FORMAT and install to (MBR type 07)")
    ap.add_argument("--esp", required=True, help="FAT32 boot partition (MBR type 0C)")
    ap.add_argument("--drivers", required=True, help="build/HAC-001 of this repository")
    ap.add_argument("--locale", default="ja-JP")
    ap.add_argument("--skip-driver", action="append", default=[], metavar="FOLDER",
                    help="driver folder to leave out, e.g. Switch-Gpu (repeatable)")
    ap.add_argument("--no-winx-layout", action="store_true",
                    help=f"do not add the copy under {WINX_PREFIX}")
    ap.add_argument("--set-active", action="store_true",
                    help="set the MBR active flag on the ESP (Windows needs it to open its BCD)")
    ap.add_argument("--allow-24h2", action="store_true")
    ap.add_argument("--hekate", metavar="DEV_OR_DIR",
                    help="FAT partition hekate boots from (device or mount point): add the UEFI and a menu entry")
    ap.add_argument("--bl33", help="bl33.bin (UEFI, winx-test build); used with --hekate")
    ap.add_argument("--bl31", help="bl31.bin; default: the one already on the hekate partition")
    ap.add_argument("--fwfetch", metavar="PROGRAM", help="Linux build of tools/fwfetch: put firmware into Windows")
    ap.add_argument("--fw-search", action="append", default=[], metavar="DIR",
                    help="where fwfetch looks, e.g. the mounted FAT partition (repeatable)")
    ap.add_argument("--fw-out", default="/var/lib/w4t-fw", help="fwfetch staging folder")
    ap.add_argument("--fw-download", action="store_true", help="let fwfetch download from the official sources")
    ap.add_argument("--check", action="store_true", help="only check; write nothing")
    ap.add_argument("--yes", action="store_true", help="do not ask before writing")
    args = ap.parse_args(argv)

    if os.geteuid() != 0:
        raise SetupError("run with sudo")
    missing = [t for t in ("wimlib-imagex", "mkfs.ntfs", "mount.ntfs-3g") if not shutil.which(t)]
    try:
        import hivex  # noqa: F401
    except ImportError:
        missing.append("python3-hivex")
    if missing:
        raise SetupError(f"missing: {', '.join(missing)}\n  sudo apt install wimtools ntfs-3g python3-hivex")

    build = check_image(args.wim, args.index, args.allow_24h2)
    root, infs, cer = find_drivers(args.drivers, set(SKIP_DRIVERS) | set(args.skip_driver))
    parse_inf(next(p for p in infs if os.path.basename(p).lower() == "nvtsdhc.inf"))
    win, boot, mbr = check_partitions(args.windows, args.esp)
    wim_dev = os.stat(args.wim).st_dev
    for part in (win, boot):
        if sysfs(part["name"], "dev") == f"{os.major(wim_dev)}:{os.minor(wim_dev)}":
            raise SetupError("the image file is on a target partition")

    if bool(args.hekate) != bool(args.bl33):
        raise SetupError("--hekate and --bl33 go together")
    if args.hekate:
        if not os.path.isdir(args.hekate):
            part = partition_info(args.hekate)
            if part["name"] in (win["name"], boot["name"]):
                raise SetupError("--hekate must be another partition than --windows / --esp")
        with hekate_directory(args.hekate) as folder:   # fail before anything is formatted
            if not os.path.isdir(ipath(folder, "bootloader", must=False)):
                raise SetupError(f"{args.hekate}: no bootloader folder, this is not the hekate partition")
            check_uefi_files(args.bl33, find_bl31(folder, args.bl31))
    if args.fwfetch:
        if not os.access(args.fwfetch, os.X_OK):
            raise SetupError(f"{args.fwfetch} is not an executable")
        for folder in args.fw_search:
            if not os.path.isdir(folder):
                raise SetupError(f"--fw-search {folder}: not a directory")

    print(f"\nimage    : {args.wim} index {args.index} (build {build})")
    print(f"Windows  : {win['dev']}  {win['size'] // MIB} MiB at {win['offset'] // MIB} MiB  -> FORMATTED")
    print(f"boot     : {boot['dev']}  {boot['size'] // MIB} MiB  (files added, not formatted)")
    print(f"drivers  : {', '.join(os.path.basename(i)[:-4] for i in infs)}")
    active = mbr["active"][boot["number"] - 1]
    if not active:
        print("active   : the boot partition is NOT active" +
              (" -> will be set" if args.set_active else
               " (bcdedit and updates in Windows will fail; add --set-active)"))
    if args.check:
        print("check only: nothing written")
        return 0
    if not args.yes and input(f"\nType {win['name']} to format it and continue: ").strip() != win["name"]:
        print("cancelled: nothing written")
        return 1

    # give the boot sector the real start: mkfs.ntfs writes 0 when it cannot ask the kernel
    run("mkfs.ntfs", "--quick", "--label", "WINDOWS", "--partition-start", str(win["offset"] // SECTOR),
        "--heads", "255", "--sectors-per-track", "63", win["dev"])
    # wimlib writes through libntfs-3g to the unmounted volume, keeping ACLs, links and reparse points
    run("wimlib-imagex", "apply", args.wim, str(args.index), win["dev"])
    with mounted(win["dev"], "ntfs") as win_mnt:
        prepare_windows(win_mnt, root, infs, cer)
        with mounted(boot["dev"], "vfat") as esp_mnt:
            install_boot_files(win_mnt, esp_mnt, mbr["signature"], win["offset"], boot["offset"],
                               args.locale, not args.no_winx_layout)
        if args.fwfetch:
            fetch_firmware(args.fwfetch, win_mnt, args.fw_search, args.fw_out, args.fw_download)
    if args.hekate:
        with hekate_directory(args.hekate) as folder:
            install_hekate(folder, args.bl33, find_bl31(folder, args.bl31))
    if args.set_active and not active:
        set_active(win["disk"], boot["number"])
    os.sync()
    print("\nDone. Not verified on a Switch." +
          (" Choose 'Windows (SwitchWOA)' in hekate." if args.hekate else
           " Boot it with the winx bl33 (winx-test branch)."))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except SetupError as e:
        sys.exit(f"error: {e}")
    except subprocess.CalledProcessError as e:
        sys.exit(f"error: command failed ({e.returncode}): {' '.join(map(str, e.cmd))}")
