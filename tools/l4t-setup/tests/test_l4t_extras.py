# SPDX-License-Identifier: GPL-2.0-only
"""hekate entry, fwfetch hand-over and w4t_getwim (no network: the UUP dump download is not tested)."""
import importlib.util
import os
import shutil
import subprocess

import pytest

HERE = os.path.dirname(os.path.abspath(__file__))


def load(name):
    spec = importlib.util.spec_from_file_location(name, os.path.join(HERE, "..", name + ".py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


ws, gw = load("w4t_winsetup"), load("w4t_getwim")


def test_hekate_entry_is_added_once_and_old_files_kept(tmp_path):
    card = tmp_path / "card"
    (card / "bootloader").mkdir(parents=True)
    (card / "switchroot/ubuntu").mkdir(parents=True)
    ini = card / "bootloader/hekate_ipl.ini"
    ini.write_bytes(b"[config]\nautoboot=0\n")
    (card / "switchroot/ubuntu/bl31.bin").write_bytes(b"A" * 5000)
    bl33 = tmp_path / "bl33.bin"
    bl33.write_bytes(b"B" * 5000)
    bl31 = ws.find_bl31(str(card), None)
    ws.check_uefi_files(str(bl33), bl31)
    ws.install_hekate(str(card), str(bl33), bl31)
    first = ini.read_bytes()
    assert first.startswith(b"[config]\nautoboot=0\n\n[Windows (SwitchWOA)]\nl4t=1\n")
    assert (card / "bootloader/hekate_ipl.ini.w4t-bak").read_bytes() == b"[config]\nautoboot=0\n"
    bl33.write_bytes(b"C" * 5000)
    ws.install_hekate(str(card), str(bl33), ws.find_bl31(str(card), None))
    assert ini.read_bytes() == first
    assert (card / "switchroot/switchwoa/bl33.bin").read_bytes() == b"C" * 5000
    assert (card / "switchroot/switchwoa/bl33.bin.w4t-bak").read_bytes() == b"B" * 5000


def test_hekate_refuses_other_folders(tmp_path):
    with pytest.raises(ws.SetupError):
        ws.install_hekate(str(tmp_path), __file__, __file__)


@pytest.mark.skipif(not os.environ.get("FWFETCH"), reason="set FWFETCH=<linux fwfetch binary>")
def test_real_fwfetch_deploys_into_windows_tree(tmp_path):
    root, win = tmp_path / "root", tmp_path / "win"
    (root / "switchroot/ubuntu").mkdir(parents=True)
    (root / "switchroot/ubuntu/bl31.bin").write_bytes(b"fake" * 1000)
    (root / "lib/firmware/tegra21x").mkdir(parents=True)
    (root / "lib/firmware/tegra21x/NETB_img.bin").write_bytes(b"fake" * 1000)
    (win / "Windows/System32/drivers").mkdir(parents=True)
    ws.fetch_firmware(os.environ["FWFETCH"], str(win), [str(root)], str(tmp_path / "fw"), False)
    assert os.listdir(win / "Windows/System32/drivers/TegraGpu")


def test_uup_pick():
    answer = {"response": {"builds": {
        "1": {"uuid": "old", "arch": "arm64", "build": "22631.1", "created": 1,
              "title": "Windows 11, version 23H2 (22631.1) arm64"},
        "2": {"uuid": "new", "arch": "arm64", "build": "22631.2", "created": 2,
              "title": "Windows 11, version 23H2 (22631.2) arm64"},
        "3": {"uuid": "x64", "arch": "amd64", "build": "22631.3", "created": 3, "title": "Windows 11 amd64"},
        "4": {"uuid": "cu", "arch": "arm64", "build": "22631.4", "created": 4,
              "title": "Cumulative Update for Windows 11"}}}}
    assert gw.pick_build(answer, "22631")["uuid"] == "new"
    with pytest.raises(SystemExit):
        gw.pick_build(answer, "22000")


@pytest.mark.skipif(not (shutil.which("7z") and shutil.which("genisoimage")), reason="needs 7z, genisoimage")
def test_wim_is_taken_out_of_an_iso(tmp_path):
    (tmp_path / "tree/sources").mkdir(parents=True)
    (tmp_path / "tree/sources/install.wim").write_bytes(b"not really a wim")
    iso = str(tmp_path / "w.iso")
    subprocess.run(["genisoimage", "-quiet", "-udf", "-o", iso, str(tmp_path / "tree")], check=True,
                   capture_output=True)
    out = tmp_path / "out"
    out.mkdir()
    target = gw.extract_wim(iso, str(out))
    assert open(target, "rb").read() == b"not really a wim"
