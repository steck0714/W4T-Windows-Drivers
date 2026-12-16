#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Host test of core.c through ctypes. Ground truth for partition numbers is sfdisk's own numbering.
needs: gcc, fdisk, sfdisk, gdisk, e2fsprogs"""
import ctypes, json, os, subprocess, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
tmp = Path(tempfile.mkdtemp())
so = tmp / "core.so"
subprocess.run(["gcc", "-std=c11", "-Wall", "-Wextra", "-shared", "-fPIC", "-o", str(so), str(HERE / "core.c")], check=True)
lib = ctypes.CDLL(str(so))

READ = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_uint64, ctypes.c_uint32, ctypes.c_void_p)
class Ext(ctypes.Structure): _fields_ = [("num", ctypes.c_uint32), ("label", ctypes.c_char * 17)]
class Item(ctypes.Structure):
    _fields_ = [("section", ctypes.c_char * 32), ("id", ctypes.c_char * 24), ("oldnum", ctypes.c_uint32),
                ("newnum", ctypes.c_uint32), ("st", ctypes.c_int)]
class Rep(ctypes.Structure): _fields_ = [("item", Item * 32), ("n", ctypes.c_int), ("nfix", ctypes.c_int)]
lib.ix_linux_partnum.argtypes = [READ, ctypes.c_void_p, ctypes.c_uint32, ctypes.c_uint64, ctypes.POINTER(ctypes.c_uint32)]
lib.ix_ext_label.argtypes = [ctypes.c_char_p, ctypes.c_char_p]
lib.ix_fix.restype = ctypes.c_long
lib.ix_fix.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.POINTER(Ext), ctypes.c_int, ctypes.c_char_p, ctypes.c_size_t, ctypes.POINTER(Rep)]
IX_SAME, IX_FIX, IX_NOMATCH, IX_AMBIG = 1, 2, 3, 4

fails = 0
def check(ok, msg):
    global fails
    print(("  ok   " if ok else "  FAIL ") + msg)
    if not ok: fails += 1

def sh(*a, inp=None):
    return subprocess.run([str(x) for x in a], check=True, capture_output=True, input=inp).stdout

def partnums(img):
    """-> {linux number: start lba} from sfdisk"""
    j = json.loads(sh("sfdisk", "-J", img))["partitiontable"]
    return {int(p["node"].replace(str(img), "")): p["start"] for p in j["partitions"]}

def run_partnum(img, expect):
    f = open(img, "rb")
    def rd(_c, lba, cnt, buf):
        f.seek(lba * 512); d = f.read(cnt * 512)
        if len(d) != cnt * 512: return -1
        ctypes.memmove(buf, d, len(d)); return 0
    cb = READ(rd)
    for num, start in sorted(expect.items()):
        out = ctypes.c_uint32(0)
        r = lib.ix_linux_partnum(cb, None, 512, start, ctypes.byref(out))
        check(r == 0 and out.value == num, f"start {start} -> p{num} (got {out.value if r == 0 else 'none'})")
    out = ctypes.c_uint32(0)
    check(lib.ix_linux_partnum(cb, None, 512, 123457, ctypes.byref(out)) == -1, "unknown start -> not found")

MB = 2048
def blank(name, mb=300):
    p = tmp / name
    with open(p, "wb") as f: f.truncate(mb << 20)
    return p

print("MBR with an empty slot 2 (Linux says p1,p3,p4)")
img = blank("m1.img")
sh("fdisk", img, inp=b"o\n" + b"".join(b"n\np\n%d\n%d\n+20M\n" % (n, 1 * MB + (n - 1) * 40 * MB) for n in (1, 3, 4)) + b"w\n")
run_partnum(img, partnums(img))

print("MBR with extended + 3 logical (p5,p6,p7)")
img = blank("m2.img")
sh("fdisk", img, inp=b"o\nn\np\n1\n\n+20M\nn\ne\n2\n\n\n" + b"n\n\n+20M\n" * 3 + b"w\n")
exp = partnums(img); check(max(exp) >= 7, f"sfdisk sees {sorted(exp)}")
run_partnum(img, {k: v for k, v in exp.items() if k != 2})

print("MBR, primaries 1 and 4 + extended in slot 2")
img = blank("m3.img")
sh("fdisk", img, inp=b"o\nn\np\n1\n\n+20M\nn\ne\n2\n\n+100M\nn\n\n+20M\nn\n\n+20M\nn\np\n4\n\n+20M\nw\n")
exp = partnums(img); run_partnum(img, {k: v for k, v in exp.items() if k != 2})

print("GPT with gaps (entries 1,3,6)")
img = blank("g1.img")
sh("sgdisk", "-n", "1:2048:+20M", "-n", "3:0:+20M", "-n", "6:0:+20M", img)
run_partnum(img, partnums(img))

print("ext label")
e = tmp / "e.img"
with open(e, "wb") as f: f.truncate(16 << 20)
sh("mkfs.ext4", "-q", "-L", "SWR-UBU", e)
head = open(e, "rb").read(2048); lab = ctypes.create_string_buffer(17)
check(lib.ix_ext_label(head, lab) == 0 and lab.value == b"SWR-UBU", "label SWR-UBU read")
check(lib.ix_ext_label(b"\0" * 2048, lab) == -1, "non-ext rejected")
sh("mkfs.ext4", "-q", "-L", "0123456789abcdef", e)
check(lib.ix_ext_label(open(e, "rb").read(2048), lab) == 0 and lab.value == b"0123456789abcdef", "16 char label, no NUL")

def fix(text, exts):
    arr = (Ext * max(1, len(exts)))(*[Ext(n, l.encode()) for n, l in exts])
    out = ctypes.create_string_buffer(len(text) + 1024); rep = Rep()
    n = lib.ix_fix(text, len(text), arr, len(exts), out, len(text) + 1024, ctypes.byref(rep))
    return (out.raw[:n] if n >= 0 else n), rep

print("ini rewrite")
ini = b"[config]\r\nautoboot=0\r\n\r\n[L4T Ubuntu]\r\nl4t=1\r\nboot_prefixes=/switchroot/ubuntu/\r\nid=SWR-UBU\r\nrootdev=mmcblk0p2\r\nr2p_action=self\r\n"
o, r = fix(ini, [(4, "SWR-UBU")])
check(o == ini.replace(b"mmcblk0p2", b"mmcblk0p4"), "p2 -> p4, CRLF and the rest byte-identical")
check(r.nfix == 1 and r.item[0].st == IX_FIX and r.item[0].oldnum == 2 and r.item[0].newnum == 4, "report says 2 -> 4")
o, r = fix(ini, [(12, "SWR-UBU")]); check(o == ini.replace(b"mmcblk0p2", b"mmcblk0p12"), "grows to two digits")
o, r = fix(ini.replace(b"p2", b"p12"), [(2, "SWR-UBU")]); check(o == ini and r.nfix == 1, "shrinks to one digit")
o, r = fix(ini, [(2, "SWR-UBU")]); check(o == ini and r.nfix == 0 and r.item[0].st == IX_SAME, "already right: nothing to do")
o, r = fix(ini, [(3, "OTHER")]); check(o == ini and r.item[0].st == IX_NOMATCH, "no label match: untouched")
o, r = fix(ini, [(3, "SWR-UBU"), (4, "SWR-UBU")]); check(o == ini and r.item[0].st == IX_AMBIG, "two labels match: untouched")
andr = b"[LineageOS]\nl4t=1\nid=SWANDR\nrootdev=mmcblk0p2\n"
o, r = fix(andr, [(4, "SWR-UBU")]); check(o == andr and r.nfix == 0, "android entry untouched")
for name, t in [("emmc=1", b"[x]\nl4t=1\nid=SWR-UBU\nemmc=1\nrootdev=mmcblk0p2\n"),
                ("usb rootdev=sda1", b"[x]\nl4t=1\nid=SWR-UBU\nrootdev=sda1\n"),
                ("commented ;rootdev", b"[x]\nl4t=1\nid=SWR-UBU\n;rootdev=mmcblk0p2\n"),
                ("no rootdev (initramfs finds it by id)", b"[x]\nl4t=1\nid=SWR-UBU\n"),
                ("not l4t", b"[x]\nid=SWR-UBU\nrootdev=mmcblk0p2\n")]:
    o, r = fix(t, [(4, "SWR-UBU")]); check(o == t and r.nfix == 0, f"{name}: untouched")
o, r = fix(b"[x]\nl4t=1\nid=SWR-UBU\nrootdev=mmcblk0p2\nrootdev=mmcblk0p3\n", [(4, "SWR-UBU")])
check(r.nfix == 0 and r.item[0].st == IX_AMBIG, "two rootdev lines: refuse")
two = b"[A]\nl4t=1\nid=SWR-UBU\nrootdev=mmcblk0p2\n[B]\nrootdev=mmcblk0p2\nid=SWR-FED\nl4t=1\n"
o, r = fix(two, [(5, "SWR-UBU"), (6, "SWR-FED")])
check(o == two.replace(b"p2\n[B]", b"p5\n[B]").replace(b"p2\nid=SWR-FED", b"p6\nid=SWR-FED") and r.nfix == 2, "two sections, key order does not matter")
nofinal = b"[x]\nl4t=1\nid=SWR-UBU\nrootdev=mmcblk0p2"
o, r = fix(nofinal, [(3, "SWR-UBU")]); check(o == nofinal[:-1] + b"3", "no newline at end of file")
o, r = fix(b"", []); check(o == b"" and r.n == 0, "empty file")

print("ALL PASSED" if not fails else f"{fails} FAILED"); sys.exit(1 if fails else 0)
