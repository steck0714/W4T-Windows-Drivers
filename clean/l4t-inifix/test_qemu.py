#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""End-to-end: boot QEMU AArch64 virt + EDK2 (AAVMF), run L4tIniFix.efi from the UEFI Shell against SD images that have
a real partition table (MBR / GPT / logical) and a real ext4 whose number does not match the ini.
usage: test_qemu.py <L4tIniFix.efi> [scenario ...]
needs: pip install pexpect; qemu-system-arm qemu-efi-aarch64 efi-shell-aa64 mtools dosfstools e2fsprogs fdisk"""
import re, shutil, subprocess, sys, tempfile
from pathlib import Path
import pexpect

EFI = Path(sys.argv[1]).resolve()
MB = 2048
UBU = b"[L4T Ubuntu]\r\nl4t=1\r\nboot_prefixes=/switchroot/ubuntu/\r\nid=SWR-UBU\r\nrootdev=mmcblk0p2\r\nr2p_action=self\r\n"
AND = b"[LineageOS]\nl4t=1\nid=SWANDR\nrootdev=mmcblk0p2\n"
IPL = b"[config]\r\nautoboot=0\r\nbootwait=3\r\n\r\n[Stock]\r\nstock=1\r\n"
FAT = "EBD0A0A2-B9E5-4433-87C0-68B6B72699C7"

def sh(*a, **k):
    return subprocess.run([str(x) for x in a], check=True, capture_output=True, **k).stdout

def build_sd(img, kind, ext):
    """ext: list of (partition number, label). Partition 1 is always the FAT with bootloader/."""
    with open(img, "wb") as f: f.truncate(256 << 20)
    if kind == "gpt":
        parts = {1: (1 * MB, 64 * MB)}
        sh("sfdisk", img, input=("label: gpt\n" + f"start={1*MB}, size={64*MB}, type={FAT}\n").encode())
        for n, _ in ext:
            st = (70 + 20 * n) * MB
            sh("sgdisk", "-n", f"{n}:{st}:+{16*MB}", "-t", f"{n}:8300", img)
            parts[n] = (st, 16 * MB)
    elif kind == "mbr":
        # slots: 1 = FAT, ext4 in slot n (n = 2..4)
        parts = {1: (1 * MB, 64 * MB)}
        sh("fdisk", img, input=b"o\nn\np\n1\n%d\n+64M\n" % (1 * MB) + b"".join(
            b"n\np\n%d\n%d\n+16M\n" % (n, (70 + 20 * n) * MB) for n, _ in ext) + b"w\n")
        for n, _ in ext: parts[n] = ((70 + 20 * n) * MB, 16 * MB)
    elif kind == "logical":
        # p1 FAT, p2 extended with logicals p5, p6 ...
        sh("fdisk", img, input=b"o\nn\np\n1\n%d\n+64M\nn\ne\n2\n%d\n\n" % (1 * MB, 70 * MB) + b"".join(b"n\nl\n\n+16M\n" for _ in ext) + b"w\n")
        j = __import__("json").loads(sh("sfdisk", "-J", img))["partitiontable"]["partitions"]
        parts = {1: (j[0]["start"], j[0]["size"])}
        logical = [p for p in j if p["node"].replace(str(img), "") not in ("1", "2")]
        for (n, _), p in zip(ext, logical):
            assert int(p["node"].replace(str(img), "")) == n, (n, p)
            parts[n] = (p["start"], p["size"])
    sh("mkfs.fat", "-F", "32", "--offset", str(parts[1][0]), img, str(parts[1][1] // 2))
    off = parts[1][0] * 512
    sh("mmd", "-i", f"{img}@@{off}", "::/bootloader", "::/bootloader/ini")
    for name, data in (("hekate_ipl.ini", IPL),):
        Path(tmp, name).write_bytes(data); sh("mcopy", "-i", f"{img}@@{off}", tmp / name, f"::/bootloader/{name}")
    for name, data in (("L4T-ubuntu.ini", UBU), ("android.ini", AND)):
        Path(tmp, name).write_bytes(data); sh("mcopy", "-i", f"{img}@@{off}", tmp / name, f"::/bootloader/ini/{name}")
    for n, label in ext:
        st, sz = parts[n]
        sh("mkfs.ext4", "-q", "-L", label, "-E", f"offset={st*512}", img, str(sz // 2))
    return off

def sd_file(img, off, path):
    return sh("mtype", "-i", f"{img}@@{off}", f"::{path}")

def sd_has(img, off, path):
    return subprocess.run(["mtype", "-i", f"{img}@@{off}", f"::{path}"], capture_output=True).returncode == 0

def run_qemu(sd, answer):
    efi = tmp / "efi.img"
    if efi.exists(): efi.unlink()
    with open(efi, "wb") as f: f.truncate(48 << 20)
    sh("mformat", "-i", efi, "-F", "::")
    sh("mmd", "-i", efi, "::/EFI", "::/EFI/BOOT")
    sh("mcopy", "-i", efi, "/usr/share/efi-shell-aa64/shellaa64.efi", "::/EFI/BOOT/BOOTAA64.EFI")
    sh("mcopy", "-i", efi, EFI, "::/L4tIniFix.efi")
    nsh = tmp / "startup.nsh"
    nsh.write_text("@echo -off\nfor %i in 0 1 2 3 4 5 6 7\n  if exist fs%i:\\L4tIniFix.efi then\n    fs%i:\n    L4tIniFix.efi\n  endif\nendfor\necho TESTDONE\n")
    sh("mcopy", "-i", efi, nsh, "::/startup.nsh")
    code, vars_ = tmp / "code.fd", tmp / "vars.fd"
    shutil.copy("/usr/share/AAVMF/AAVMF_CODE.fd", code); shutil.copy("/usr/share/AAVMF/AAVMF_VARS.fd", vars_)
    for p in (code, vars_): p.write_bytes(p.read_bytes().ljust(64 << 20, b"\0"))
    cmd = ["qemu-system-aarch64", "-M", "virt", "-cpu", "cortex-a57", "-m", "512", "-nographic", "-net", "none",
           "-drive", f"if=pflash,format=raw,readonly=on,file={code}", "-drive", f"if=pflash,format=raw,file={vars_}",
           "-drive", f"file={efi},format=raw,if=none,id=d0", "-device", "virtio-blk-pci,drive=d0",
           "-drive", f"file={sd},format=raw,if=none,id=d1", "-device", "virtio-blk-pci,drive=d1"]
    c = pexpect.spawn(cmd[0], cmd[1:], encoding="utf-8", timeout=180, maxread=65536)
    log = ""
    try:
        i = c.expect(["Press Y or Enter to apply", "Nothing to change", "Cannot|cannot", pexpect.EOF, pexpect.TIMEOUT])
        log += c.before + (c.after if isinstance(c.after, str) else "")
        if i == 0:
            c.send(answer)
            c.expect(["Press any key to exit"]); log += c.before
        elif i in (1, 2):
            c.expect(["Press any key to exit"]); log += c.before
        else:
            return log + "\n[no prompt seen]"
        c.send(" ")
        c.expect("TESTDONE"); log += c.before
    except (pexpect.TIMEOUT, pexpect.EOF):
        log += "\n[timeout/eof] " + (c.before or "")
    finally:
        c.close(force=True)
    return re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", log)

fails = 0
def check(ok, msg):
    global fails
    print(("  ok   " if ok else "  FAIL ") + msg)
    if not ok: fails += 1

def scenario(name, kind, ext, answer, expect):
    print(name)
    img = tmp / "sd.img"; off = build_sd(img, kind, ext)
    before = sd_file(img, off, "/bootloader/ini/L4T-ubuntu.ini")
    log = run_qemu(img, answer)
    after = sd_file(img, off, "/bootloader/ini/L4T-ubuntu.ini")
    bak = sd_file(img, off, "/bootloader/ini/L4T-ubuntu.ini.bak") if sd_has(img, off, "/bootloader/ini/L4T-ubuntu.ini.bak") else None
    check(after == expect(before) if expect else after == before, "ini is " + ("the expected fix (only the digits differ)" if expect else "untouched"))
    check(sd_file(img, off, "/bootloader/ini/android.ini") == AND, "android.ini untouched")
    check(sd_file(img, off, "/bootloader/hekate_ipl.ini") == IPL, "hekate_ipl.ini untouched")
    return log, before, after, bak

tmp = Path(tempfile.mkdtemp())
SCEN = {}
def sc(f): SCEN[f.__name__] = f; return f

@sc
def mbr():
    log, b, a, bak = scenario("mbr: ext4 in slot 4, ini says p2", "mbr", [(4, "SWR-UBU")], "y", lambda x: x.replace(b"mmcblk0p2", b"mmcblk0p4"))
    check(bak == b, "backup is the original file"); check("fixed and verified" in log, "tool says fixed and verified")
    if "fixed and verified" not in log: print(log[-1500:])
@sc
def gpt():
    log, b, a, bak = scenario("gpt: ext4 is entry 6 (entries 2-5 empty), ini says p2", "gpt", [(6, "SWR-UBU")], "y", lambda x: x.replace(b"mmcblk0p2", b"mmcblk0p6"))
    check(bak == b, "backup is the original file")
    if bak != b: print(log[-1500:])
@sc
def logical():
    log, b, a, bak = scenario("logical: ext4 is p5 inside an extended partition", "logical", [(5, "SWR-UBU")], "\r", lambda x: x.replace(b"mmcblk0p2", b"mmcblk0p5"))
    check(bak == b, "backup is the original file (Enter also confirms)")
    if bak != b: print(log[-1500:])
@sc
def cancel():
    log, b, a, bak = scenario("cancel: any other key", "mbr", [(4, "SWR-UBU")], "n", None)
    check(bak is None, "no backup created"); check("Cancelled" in log, "says cancelled")
@sc
def nomatch():
    log, b, a, bak = scenario("two ext4, neither is labeled SWR-UBU", "mbr", [(3, "OTHER"), (4, "DATA")], "y", None)
    check(bak is None, "no backup created"); check("Nothing to change" in log, "says nothing to change")
@sc
def ambiguous():
    log, b, a, bak = scenario("two ext4 both labeled SWR-UBU", "mbr", [(3, "SWR-UBU"), (4, "SWR-UBU")], "y", None)
    check(bak is None, "no backup created"); check("ambiguous" in log, "says ambiguous")
@sc
def already():
    log, b, a, bak = scenario("ext4 is already p2", "mbr", [(2, "SWR-UBU")], "y", None)
    check(bak is None, "no backup created"); check("is correct" in log, "says it is correct")

@sc
def rerun():
    print("run it twice: the second run changes nothing and keeps the first backup")
    img = tmp / "sd.img"; off = build_sd(img, "mbr", [(4, "SWR-UBU")])
    orig = sd_file(img, off, "/bootloader/ini/L4T-ubuntu.ini")
    run_qemu(img, "y")
    once = sd_file(img, off, "/bootloader/ini/L4T-ubuntu.ini")
    log = run_qemu(img, "y")
    check(once == orig.replace(b"mmcblk0p2", b"mmcblk0p4"), "first run fixed it")
    check(sd_file(img, off, "/bootloader/ini/L4T-ubuntu.ini") == once, "second run left the ini as it was")
    check(sd_file(img, off, "/bootloader/ini/L4T-ubuntu.ini.bak") == orig, "backup is still the original, not the fixed file")
    check("Nothing to change" in log, "second run says nothing to change")

@sc
def two_fats():
    # Regression: the plan was made from the first FAT with bootloader/ but written to the last one.
    print("two FAT partitions with bootloader/: only the one that was analysed is written")
    img = tmp / "sd.img"; off = build_sd(img, "mbr", [(4, "SWR-UBU")])
    st2, sz2 = 100 * MB, 48 * MB
    sh("sfdisk", "--append", img, input=f"start={st2}, size={sz2}, type=c\n".encode())
    sh("mkfs.fat", "-F", "32", "--offset", str(st2), img, str(sz2 // 2))
    off2 = st2 * 512
    other = b"[Other card layout]\nl4t=1\nid=SOMETHING-ELSE\nrootdev=mmcblk0p9\n"
    sh("mmd", "-i", f"{img}@@{off2}", "::/bootloader", "::/bootloader/ini")
    (tmp / "other.ini").write_bytes(other)
    sh("mcopy", "-i", f"{img}@@{off2}", tmp / "other.ini", "::/bootloader/ini/L4T-ubuntu.ini")
    log = run_qemu(img, "y")
    check(sd_file(img, off, "/bootloader/ini/L4T-ubuntu.ini") == UBU.replace(b"mmcblk0p2", b"mmcblk0p4"), "the analysed ini got the fix")
    check(sd_file(img, off2, "/bootloader/ini/L4T-ubuntu.ini") == other, "the ini on the other FAT is untouched")
    check(not sd_has(img, off2, "/bootloader/ini/L4T-ubuntu.ini.bak"), "no backup appeared on the other FAT")

@sc
def shrink():
    print("the new number is shorter (p10 -> p4): the file is truncated, no stale byte is left")
    img = tmp / "sd.img"; off = build_sd(img, "mbr", [(4, "SWR-UBU")])
    orig = UBU.replace(b"mmcblk0p2", b"mmcblk0p10")
    (tmp / "p10.ini").write_bytes(orig)
    sh("mcopy", "-o", "-i", f"{img}@@{off}", tmp / "p10.ini", "::/bootloader/ini/L4T-ubuntu.ini")
    run_qemu(img, "y")
    check(sd_file(img, off, "/bootloader/ini/L4T-ubuntu.ini") == orig.replace(b"mmcblk0p10", b"mmcblk0p4"), "ini is exactly one byte shorter, only the number changed")
    check(sd_file(img, off, "/bootloader/ini/L4T-ubuntu.ini.bak") == orig, "backup is the original file")

@sc
def disk_full():
    # Regression: a failed backup write left an empty .bak behind, and the next run took it for a valid backup.
    print("FAT is full on the first run: no .bak is left behind, and the next run makes a real one")
    img = tmp / "sd.img"; off = build_sd(img, "mbr", [(4, "SWR-UBU")])
    vol = f"{img}@@{off}"
    free = int(re.search(r"([\d ]+) bytes free", sh("mdir", "-i", vol, "::/").decode()).group(1).replace(" ", ""))
    with open(tmp / "fill", "wb") as f: f.truncate(free)
    sh("mcopy", "-i", vol, tmp / "fill", "::/fill")
    log = run_qemu(img, "y")
    check("cannot write backup" in log, "tool reports that the backup could not be written")
    check(sd_file(img, off, "/bootloader/ini/L4T-ubuntu.ini") == UBU, "ini is untouched")
    check(not sd_has(img, off, "/bootloader/ini/L4T-ubuntu.ini.bak"), "no partial .bak is left")
    sh("mdel", "-i", vol, "::/fill")
    run_qemu(img, "y")
    check(sd_file(img, off, "/bootloader/ini/L4T-ubuntu.ini") == UBU.replace(b"mmcblk0p2", b"mmcblk0p4"), "after freeing space the ini is fixed")
    check(sd_has(img, off, "/bootloader/ini/L4T-ubuntu.ini.bak") and sd_file(img, off, "/bootloader/ini/L4T-ubuntu.ini.bak") == UBU, "and the backup is the original file")

names = sys.argv[2:] or list(SCEN)
for n in names: SCEN[n]()
print("ALL PASSED" if not fails else f"{fails} FAILED"); sys.exit(1 if fails else 0)
