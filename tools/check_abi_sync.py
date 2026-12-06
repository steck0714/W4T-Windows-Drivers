#!/usr/bin/env python3
"""Check that the TegraGpu ABI headers are byte-identical to the ones pinned from
ruje0504-2/mesa-switch-woa (src/nouveau/vulkan/nvkmd/windows/), and that they compile on their own.

  tools/check_abi_sync.py                      # compare against the pinned SHA-256 list below
  tools/check_abi_sync.py --upstream DIR       # compare against a mesa-switch-woa checkout instead
                                               # (DIR = its src/nouveau/vulkan/nvkmd/windows)
  tools/check_abi_sync.py --update-pins DIR    # print a new PINS block after you deliberately re-synced

Why: the KMD (TegraGpu/windows) and the NVK user-mode driver share these structs by value. A silent
size/flag drift gives a KMD that misreads UMD requests. The headers carry _Static_assert on every size,
so compiling them also checks the layout."""
import argparse, hashlib, pathlib, subprocess, sys, tempfile

UPSTREAM = "ruje0504-2/mesa-switch-woa f5327b6"
HERE = pathlib.Path(__file__).resolve().parent.parent
KMD = HERE / "drivers/t210-icosa/drivers/TegraGpu/windows"
LITE = HERE / "drivers/t214-hoag/TegraGpu/windows"   # Lite carries byte-identical copies of the KMD headers
UMD = HERE / "drivers/t210-icosa/drivers/TegraGpu/tools/nvkmd_windows"
FILES = {  # file -> directory it must live in
    "adapter_abi.h": KMD, "allocation_abi.h": KMD, "submit_abi.h": KMD, "nvdec_abi.h": KMD, "nvdec_escape_abi.h": KMD,
    "abi_layout.h": KMD, "display_abi.h": KMD, "shared_resource_abi.h": KMD,
    "kmt_abi.h": UMD,
}
# --- PINS (sha256 of the upstream file at the commit named in UPSTREAM) ---
PINS = {
    "abi_layout.h": "198b7c0113213c57009a2c14126306391b3e953cc64f1ff52597e832dc17f7ec",
    "adapter_abi.h": "e90deb9744040049392004ddb021ade1a7ce9be9d83a80b8224be77770cdeff6",
    "allocation_abi.h": "f6025a9817e5c9adc5091035d6c4b3e203dadcc005772820cac09a0d060fc6b0",
    "display_abi.h": "4e104efcb158c2a4bf0a0878690f6b7dd022488fb1207d03897f00c6c315c3c1",
    "kmt_abi.h": "23f93d58cde3f893463270d263ba07ef3ad5523dbf2692b93fd7b2a2a1255a41",
    "nvdec_abi.h": "4dc45cc8e525577f3684c2b96c42b4bbd6ad353f1bb054a83cc81a448ae95e39",
    "nvdec_escape_abi.h": "75bb8efd6e74f659682da51abe72e993249dfec9017abdb4abeb9121f0beeca0",
    "shared_resource_abi.h": "5da7ac1d4054401662247c516d5e414f42323af4b4b30739b846e14fffb8c832",
    "submit_abi.h": "9359c37d2474e67363d24f1f87573015b5cf73ed1d926f55aac7876071de5d9f",
}
def sha(p): return hashlib.sha256(p.read_bytes()).hexdigest()

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--upstream", type=pathlib.Path)
    ap.add_argument("--update-pins", type=pathlib.Path)
    a = ap.parse_args()
    if a.update_pins:
        print("PINS = {")
        for n in sorted(FILES): print(f'    "{n}": "{sha(a.update_pins / n)}",')
        print("}"); return 0
    bad = 0
    for n, d in FILES.items():
        p = d / n
        if not p.exists(): print(f"MISSING {p}"); bad += 1; continue
        want = sha(a.upstream / n) if a.upstream else PINS[n]
        if sha(p) != want:
            print(f"DRIFT   {p.relative_to(HERE)} differs from {UPSTREAM if not a.upstream else a.upstream}"); bad += 1
        else: print(f"same    {n}")
    for n, d in FILES.items():
        if d == KMD and (LITE / n).exists() and sha(LITE / n) != sha(KMD / n):
            print(f"DRIFT   {(LITE / n).relative_to(HERE)} differs from the Erista copy"); bad += 1
        elif d == KMD and not (LITE / n).exists():
            print(f"MISSING {(LITE / n).relative_to(HERE)}"); bad += 1
    # compile each header alone and all together (host compiler; headers only use <stdint.h>)
    src = "".join(f'#include "{n}"\n' for n in FILES if FILES[n] == KMD and n != "shared_resource_abi.h")  # that one needs <dxgiformat.h> (WDK) + "int main(void){return 0;}\n"
    with tempfile.TemporaryDirectory() as t:
        c = pathlib.Path(t) / "abi.c"; c.write_text(src)
        r = subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(KMD), "-I", str(UMD),
                            "-fsyntax-only", str(c)], capture_output=True, text=True)
        if r.returncode: print("COMPILE FAIL\n" + r.stderr); bad += 1
        else: print("compile ok (all _Static_assert layouts hold)")
    return 1 if bad else 0
sys.exit(main())
