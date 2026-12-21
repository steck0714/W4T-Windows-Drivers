#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Keep TegraGpu (ruje, ACPI\\SWOA0F02) and SwitchGpu (hayato41200, ACPI\\SWOA0F01) in agreement.

  python3 -I tools/check_switchgpu_contract.py      (from drivers/t210-icosa/drivers/TegraGpu)

The two drivers are separate binaries that never load together (their ACPI nodes are mutually
exclusive), but they program the same GM20B on the same Erista. SwitchGpu has run on a console, so
where the two disagree the difference has to be explained. Static text checks only: no hardware, no
WDK. Exit status 1 on a MISMATCH; WARN lines are known, explained differences.
"""
import re
import sys
from pathlib import Path

here = Path(__file__).resolve().parents[1]
sw = here.parent / "SwitchGpu" / "src"
read = lambda p: p.read_text(encoding="utf-8", errors="replace")
sw_pll, sw_main = read(sw / "swgpu-gpcpll.inc"), read(sw / "switchgpu.c")
sw_blit = read(sw / "swgpu-blit.inc")
tg_clk = read(here / "platform/t210_clock.c")
tg_clkh = read(here / "platform/t210_clock.h")
tg_pwr = read(here / "platform/t210_power.c")
tg_mmu = read(here / "core/gm20b_mmu.c")

fails, warns, ok = [], [], 0


def num(s):
    s = s.strip().rstrip("uUlL")
    return int(s, 0)


def define(text, name):
    m = re.search(r"^#define\s+%s\s+\(?([^\s/()]+(?:\s*<<\s*\d+)?)\)?" % re.escape(name), text, re.M)
    if not m:
        raise SystemExit(f"cannot find #define {name}")
    v = m.group(1)
    sh = re.match(r"(\w+)\s*<<\s*(\d+)", v)
    return (num(sh.group(1)) << int(sh.group(2))) if sh else num(v)


def same(what, a, b, fmt="0x%x"):
    global ok
    if a == b:
        ok += 1
    else:
        fails.append(f"MISMATCH {what}: SwitchGpu {fmt % a} vs TegraGpu {fmt % b}")


# 1. GPCPLL register offsets and bits.
for sname, tname in [("F2C_CFG", "CFG"), ("F2C_COEFF", "COEFF"), ("F2C_SEL", "VCO"), ("F2C_OUT", "OUT"),
                     ("F2C_BYPASS", "BYPASS"), ("F2C_COUNT_CFG", "COUNT_CFG"), ("F2C_COUNT_VAL", "COUNT_VAL"),
                     ("F2C_ENABLE", "ENABLE"), ("F2C_IDDQ", "IDDQ"), ("F2C_SYNC", "SYNC"),
                     ("F2C_LOCK_OFF", "LOCKDET_OFF"), ("F2C_LOCK", "LOCK")]:
    t = tg_clk
    # LOCK is written as (1u << 17) on the TegraGpu side.
    same(f"GPCPLL {sname}/{tname}", define(sw_pll, sname), define(t, tname))
same("GPCPLL reference kHz", define(sw_pll, "F2C_REF_KHZ"), define(tg_clkh, "TG_GPU_REFERENCE_KHZ"), "%u")
same("out divider field vcodiv", define(sw_pll, "F2C_VCO_DIV"), define(tg_clk, "OUT_VCODIV_MASK"))
same("out divider 1:2 value", 0x200, define(tg_clk, "OUT_VCODIV_BY2"))

# 2. Settle after LOCK (SwitchGpu 0.12.4, hardware) and SEL_VCO / BYPASSCTRL handling.
m = re.search(r"Us\((\d+)u\);\s*if \(!F2cUpdate\(Dev, F2C_CFG, F2C_SYNC, F2C_SYNC\)", sw_pll)
same("LOCK settle us", int(m.group(1)) if m else -1, define(tg_clk, "LOCK_SETTLE_US"), "%d")
for label, pat in [("clears global BYPASSCTRL before SEL_VCO", r"F2cUpdate\(Dev,\s*F2C_BYPASS,\s*1u,\s*0u\)")]:
    if not re.search(pat, sw_pll):
        fails.append(f"SwitchGpu no longer {label}: re-check the rule below")
    elif not re.search(r"clk_update\(io,\s*BYPASS,\s*1,\s*0\)", tg_clk):
        fails.append(f"MISMATCH TegraGpu does not: {label}")
    else:
        ok += 1

# 3. Lock polling: nvgpu 501, SwitchGpu 300 (explained, not a mismatch).
m = re.search(r"for \(i = 0u; i < (\d+)u; \+\+i\) \{\s*Us\(1u\);\s*if \(Rd\(Dev->Bar0, F2C_CFG\) & F2C_LOCK\)", sw_pll)
if m and int(m.group(1)) != define(tg_clk, "LOCK_TIMEOUT_US"):
    warns.append(f"WARN lock timeout: SwitchGpu {m.group(1)} polls vs TegraGpu {define(tg_clk, 'LOCK_TIMEOUT_US')} "
                 "(nvgpu lock_timeout 500 + 1). TegraGpu follows nvgpu; the longer wait only matters on a failing PLL.")

# 4. CVB: speedo fuse, floor, decodings, and the 460.8 MHz row.
fuse = re.search(r"pa\.QuadPart\s*=\s*(0x[0-9A-Fa-f]+)ll;.*?Rd\(fuse,\s*(0x[0-9A-Fa-f]+)u\)", sw_pll, re.S)
same("speedo fuse address", num(fuse.group(1)) + num(fuse.group(2)), define(tg_clk, "SPEEDO_FUSE"))
same("voltage floor uV", num(re.search(r"uv = (\d+)", sw_pll).group(1)), define(tg_clk, "VMIN_UV"), "%u")
rows = re.search(r"cvb\[\]\[2\]\s*=\s*\{(.*?)\};", sw_pll, re.S).group(1)
rows = [tuple(num(x) for x in r) for r in re.findall(r"\{\s*(-?\d+)\s*,\s*(-?\d+)\s*\}", rows)]
c2 = num(re.search(r"F2cRound100\((\d+) \* speeds", sw_pll).group(1))
step = define(sw_pll, "F2C_CAP_KHZ") // len(rows)
for name, khz in (("TG_GPU_FIXED_KHZ", define(tg_clkh, "TG_GPU_FIXED_KHZ")),
                  ("TG_GPU_OVERCLOCK_KHZ", define(tg_clkh, "TG_GPU_OVERCLOCK_KHZ"))):
    m = re.search(r"\{\s*%s,\s*(-?\d+),\s*(-?\d+),\s*(\d+)\s*\}" % name, tg_clk)
    t = tuple(int(x) for x in m.groups())
    if khz % step == 0 and khz // step <= len(rows):
        same(f"CVB row {khz} kHz (c0, c1)", rows[khz // step - 1], t[:2], "%s")
        same(f"CVB row {khz} kHz c2", c2, t[2], "%d")
    else:
        warns.append(f"WARN {khz} kHz: SwitchGpu stops at {define(sw_pll, 'F2C_CAP_KHZ')} kHz and never leaves the "
                     "1.000 V boot rail; TegraGpu's row for this clock has no SwitchGpu counterpart (unverified).")
for expr in ("RawSpeedo - 75", r"1082 \* \(LONG\)RawSpeedo / 100 - 1662\) / 10"):
    if not re.search(expr, sw_pll):
        fails.append(f"SwitchGpu speedo decoding changed: {expr}")
    else:
        ok += 1
if not (re.search(r"-\s*75", tg_clk) and "1082u * raw / 100u" in tg_clk and "1662" in tg_clk):
    fails.append("TegraGpu speedo decodings no longer match SwitchGpu's three")

# 5. Rail: MAX77621 1.000 V code, PLLP_OUT5 204 MHz, boot voltage.
sw_v = define(sw_main, "VDD_GPU_1000MV")
stepuv = 6250
same("1.000 V rail code (enable | code)", sw_v, 0x80 | ((define(tg_pwr, "GPU_BOOT_UV") - 606250) // stepuv))
sw_out5 = (define(sw_main, "PLLP_OUT5_204MHZ") | define(sw_main, "PLLP_OUT5_OVRRIDE") |
           define(sw_main, "PLLP_OUT5_CLKEN") | define(sw_main, "PLLP_OUT5_RSTN"))
same("PLLP_OUT5 204 MHz word", sw_out5, define(tg_pwr, "OUT5_204MHZ"))

# 6. GPU MMU page-directory entry (was listed as unverified in PROGRESS.md).
sw_pde = re.search(r"\|\s*\((\d+)ull << 32\)", sw_blit).group(1)
tg_pde = re.search(r"UINT64_C\((\d+)\) << 32\)", tg_mmu).group(1)
same("PDE flag word (<< 32)", int(sw_pde), int(tg_pde), "%d")
if "<< 24" not in sw_blit or "<< 24" not in tg_mmu:
    fails.append("PDE address shift (<< 24) missing on one side")
else:
    ok += 1

for w in warns:
    print(w)
for f in fails:
    print(f)
print(f"check_switchgpu_contract: {ok} checks agree, {len(warns)} explained, {len(fails)} mismatch")
sys.exit(1 if fails else 0)
