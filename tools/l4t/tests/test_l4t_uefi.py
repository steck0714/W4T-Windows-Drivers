import gzip, struct, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import l4t_uefi as L

def img(efi):
    b = bytearray(0x200)
    b[0x38:0x3C] = b"ARM\x64"
    struct.pack_into("<QQ", b, 8, 0x80000, 0x1000)
    if efi:
        b[0:2] = b"MZ"; struct.pack_into("<I", b, 0x3C, 0x40); b[0x40:0x44] = b"PE\0\0"
    return bytes(b)

def test_efi_stub_detected():
    r = L.inspect_image(img(True)); assert r["efi_stub"] and r["is_arm64_image"]

def test_no_stub():
    r = L.inspect_image(img(False)); assert r["is_arm64_image"] and not r["efi_stub"] and r["notes"]

def test_not_arm64():
    assert not L.inspect_image(b"\0" * 100)["is_arm64_image"]

def test_mz_without_pe_is_not_stub():
    b = bytearray(img(False)); b[0:2] = b"MZ"; struct.pack_into("<I", b, 0x3C, 0x40)
    assert not L.inspect_image(bytes(b))["efi_stub"]

def bootimg_v0(kernel, ramdisk, page=2048):
    h = bytearray(page); h[:8] = b"ANDROID!"
    struct.pack_into("<9I", h, 8, len(kernel), 0, len(ramdisk), 0, 0, 0, 0, page, 0)
    pad = lambda x: x + b"\0" * (-len(x) % page)
    return bytes(h) + pad(kernel) + pad(ramdisk)

def test_bootimg_roundtrip():
    k, r = img(True), b"rd" * 700
    b = L.parse_bootimg(bootimg_v0(k, r)); assert b["kernel"] == k and b["ramdisk"] == r

def test_check_cli_gzip_bootimg(tmp_path, capsys):
    p = tmp_path / "boot.img"; p.write_bytes(bootimg_v0(gzip.compress(img(True)), b"x"))
    assert L.main(["check", str(p)]) == 0
    p.write_bytes(bootimg_v0(img(False), b"x")); assert L.main(["check", str(p)]) == 2

def test_make_grub(tmp_path):
    g = tmp_path / "g.efi"; g.write_bytes(b"G")
    assert L.main(["make-grub", str(tmp_path / "esp"), "--grub", str(g)]) == 0
    cfg = (tmp_path / "esp/EFI/SwitchL4T/grub.cfg").read_text()
    assert "linux  ($l4t)/switchroot/ubuntu/Image root=LABEL=SWR-UBU" in cfg and "devicetree" in cfg and "\r" not in cfg
    assert (tmp_path / "esp/EFI/SwitchL4T/grubaa64.efi").read_bytes() == b"G"
