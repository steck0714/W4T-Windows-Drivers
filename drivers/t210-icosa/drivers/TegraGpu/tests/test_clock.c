/* SPDX-License-Identifier: MIT */
#include "../platform/t210_clock.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint32_t registers[0x140000 / 4];
static bool counter_bad, no_lock, slowdown_stuck, pmic_fail;
static uint32_t writes, target_khz, speedo_raw;
/* Hardware facts from SwitchGpu (hayato41200) running on an Erista:
 * LOCK reads set ~1 us after ENABLE, so the switch to the VCO must wait. */
static uint32_t us_since_enable, vco_switches, sel_vco_hidden_polls;
static uint8_t vout, dvs;
static void forbid(uint32_t off)
{
    /* Legacy GPCPLL must never touch the NA/DVFS registers (C1-only). */
    assert(off != 0x137010 && off != 0x137014 && off != 0x13700c &&
           off != 0x137018 && off != 0x132820 && off != 0x021944 && off != 0x021948);
}
static uint32_t read_reg(void *ctx, uint32_t address)
{
    (void)ctx;
    if (address == 0x57137100 && sel_vco_hidden_polls && (registers[0x137100 / 4] & 1)) {
        --sel_vco_hidden_polls;   /* write accepted, read-back still 0 for a few polls */
        return registers[0x137100 / 4] & ~1u;
    }
    if (address == 0x7000f930) return speedo_raw; /* FUSE_CPU_SPEEDO_2 shadow: the GPU speed bin */
    assert(address >= 0x57000000 && address < 0x57140000);
    return registers[(address - 0x57000000) / 4];
}
static void write_reg(void *ctx, uint32_t address, uint32_t value)
{
    uint32_t off = address - 0x57000000;
    (void)ctx;
    assert(address >= 0x57000000 && address < 0x57140000);
    forbid(off);
    ++writes;
    if (off == 0x020160 && slowdown_stuck && !(value & 0x003f0000)) return;
    if (off == 0x137100 && (value & 1) && !(registers[off / 4] & 1)) {
        /* bypass -> VCO: lock must have settled, out divider must be 1:2 */
        assert(us_since_enable >= 100);
        assert((registers[0x137250 / 4] & 0x3f00) == 0x200);
        assert(registers[0x137340 / 4] == 0); /* SEL_VCO is ignored while BYPASSCTRL is 1 */
        ++vco_switches;
    }
    if (off == 0x137000 && (value & 1) && !(registers[off / 4] & 1)) us_since_enable = 0;
    registers[off / 4] = value;
    if (off == 0x137000) {
        /* LOCK (bit 17) follows ENABLE with a valid coefficient. */
        if ((value & 1) && !no_lock && !(value & 0x10)) registers[off / 4] |= 1u << 17;
        else registers[off / 4] &= ~(1u << 17);
    }
    if (off == 0x134124 && value == 0x00110320) {
        uint32_t coeff = registers[0x137004 / 4] & 0x3fffff;
        uint32_t n = (coeff >> 8) & 0xff, pl = coeff >> 16, m = coeff & 0xff;
        /* PLL must be enabled, locked, synced and selected before counting. */
        assert((registers[0x137000 / 4] & 0x20007) == 0x20005);
        assert(registers[0x137100 / 4] & 1);
        assert(!(registers[0x20160 / 4] & 0x003f0000));
        assert(m == 1 && 38400u * n / pl / 2 == target_khz);
        assert(38400u * n >= 1300000u && 38400u * n <= 2600000u);
        registers[0x134128 / 4] = counter_bad ? 3200 : target_khz / 48;
    }
}
static bool read_pmic(void *ctx, uint8_t address, uint8_t reg, uint8_t *value)
{
    (void)ctx; assert(address == 0x1c);
    *value = reg == 0 ? vout : dvs;
    return true;
}
static bool write_pmic(void *ctx, uint8_t addr, uint8_t reg, uint8_t value)
{
    (void)ctx; assert(addr == 0x1c && (reg == 0 || reg == 1));
    assert(!(registers[0x137000 / 4] & 1)); /* voltage before PLL start */
    if (pmic_fail) return false;
    if (reg == 0) vout = value; else dvs = value;
    return true;
}
static void delay(void *ctx, uint32_t us) { (void)ctx; us_since_enable += us; }
static void reset(void)
{
    memset(registers, 0, sizeof(registers));
    registers[0] = 0x12b000a1;           /* Erista PMC_BOOT_0 */
    registers[0x137000 / 4] = 2;         /* IDDQ, PLL off */
    registers[0x20798 / 4] = 0x105;
    registers[0x20160 / 4] = 0x00220000;
    vout = dvs = 0x80 | 31;
    target_khz = TG_GPU_FIXED_KHZ; speedo_raw = 2000;
    counter_bad = no_lock = slowdown_stuck = pmic_fail = false;
    writes = 0; us_since_enable = 0; vco_switches = 0; sel_vco_hidden_polls = 0;
}
int main(void)
{
    struct tg_gpu_power p = {.owned = true, .ready = true, .pmic_address = 0x1c};
    struct tg_gpu_power_io io = {NULL, read_reg, write_reg, read_pmic, write_pmic, delay, NULL};
    struct tg_gpu_clock c = {0};
    /* Expected values computed independently from the nouveau gm20b CVB table
     * (c0, c1, c2 per frequency; ((c2*s/100 + c1)*s/100 + c0) in uV, up to whole
     * mV, floor 950 mV, up to the 6.25 mV grid). Smallest speedo reading is used. */
    assert(tg_gpu_clock_required_uv(0, TG_GPU_FIXED_KHZ) == UINT32_MAX);      /* fuse unreadable */
    assert(tg_gpu_clock_required_uv(75, TG_GPU_FIXED_KHZ) == UINT32_MAX);     /* speedo <= 0 */
    assert(tg_gpu_clock_required_uv(0x10000, TG_GPU_FIXED_KHZ) == UINT32_MAX);
    assert(tg_gpu_clock_required_uv(2000, 1234567) == UINT32_MAX);            /* unsupported profile */
    assert(tg_gpu_clock_required_uv(2000, TG_GPU_FIXED_KHZ) == 950000);       /* vmin floor */
    assert(tg_gpu_clock_required_uv(2300, TG_GPU_FIXED_KHZ) == 950000);
    assert(tg_gpu_clock_required_uv(1700, TG_GPU_FIXED_KHZ) == 1012500);
    assert(tg_gpu_clock_required_uv(1500, TG_GPU_FIXED_KHZ) == 1100000);
    assert(tg_gpu_clock_required_uv(1400, TG_GPU_FIXED_KHZ) == 1150000);      /* exactly the rail limit */
    assert(tg_gpu_clock_required_uv(2300, TG_GPU_OVERCLOCK_KHZ) == 987500);
    assert(tg_gpu_clock_required_uv(2000, TG_GPU_OVERCLOCK_KHZ) == 1087500);
    assert(tg_gpu_clock_required_uv(1700, TG_GPU_OVERCLOCK_KHZ) == UINT32_MAX); /* would need > 1.150 V */
    assert(tg_gpu_clock_required_uv(1400, TG_GPU_OVERCLOCK_KHZ) == UINT32_MAX);
    reset();
    assert(tg_gpu_clock_start(&io, &p, target_khz, &c) == TG_GPU_CLOCK_OK);
    assert(c.measured_khz == 460800 && c.counter == 9600 && c.stage == 5);
    assert(c.rail_uv == 950000 && (vout & 0x7f) == 55 && (dvs & 0x7f) == 55);
    assert(registers[0x20798 / 4] == 0x105);
    assert(vco_switches == 1);
    assert((registers[0x137250 / 4] & 0x3f00) == 0); /* out divider back to 1:1 */
    assert(registers[0x20160 / 4] == 0); /* persists beyond the counter sample */
    assert(tg_gpu_clock_stop(&io, &c) == TG_GPU_CLOCK_OK);
    assert(!c.owned && !c.running && registers[0x137000 / 4] == 2);
    assert(registers[0x20160 / 4] == 0x00220000 && !(registers[0x137100 / 4] & 1));
    reset(); memset(&c, 0, sizeof(c)); slowdown_stuck = true;
    assert(tg_gpu_clock_start(&io, &p, target_khz, &c) == TG_GPU_CLOCK_READBACK_ERROR);
    assert(c.owned && !c.running);
    assert(tg_gpu_clock_stop(&io, &c) == TG_GPU_CLOCK_OK);
    assert(registers[0x20160 / 4] == 0x00220000);
    reset(); memset(&c, 0, sizeof(c)); counter_bad = true;
    assert(tg_gpu_clock_start(&io, &p, target_khz, &c) == TG_GPU_CLOCK_COUNTER_ERROR);
    assert(c.owned);
    assert(tg_gpu_clock_stop(&io, &c) == TG_GPU_CLOCK_OK);
    reset(); memset(&c, 0, sizeof(c)); no_lock = true;
    assert(tg_gpu_clock_start(&io, &p, target_khz, &c) == TG_GPU_CLOCK_CALIBRATION_ERROR);
    assert(!(registers[0x137100 / 4] & 1)); /* never switched to an unlocked VCO */
    assert(tg_gpu_clock_stop(&io, &c) == TG_GPU_CLOCK_OK);
    assert(registers[0x137000 / 4] == 2);
    reset(); memset(&c, 0, sizeof(c)); registers[0x137000 / 4] = 2 | 0x10; /* lock detector off */
    assert(tg_gpu_clock_start(&io, &p, target_khz, &c) == TG_GPU_CLOCK_OK);
    assert(tg_gpu_clock_stop(&io, &c) == TG_GPU_CLOCK_OK);
    reset(); memset(&c, 0, sizeof(c)); pmic_fail = true;
    assert(tg_gpu_clock_start(&io, &p, target_khz, &c) == TG_GPU_CLOCK_RAIL_ERROR);
    assert(!c.owned && !writes);
    reset(); memset(&c, 0, sizeof(c)); registers[0x137000 / 4] = 1;
    assert(tg_gpu_clock_start(&io, &p, target_khz, &c) == TG_GPU_CLOCK_BAD_STATE);
    assert(!writes && !c.owned);
    reset(); memset(&c, 0, sizeof(c)); registers[0] = 0x12e000b1; /* Mariko is not this path */
    assert(tg_gpu_clock_start(&io, &p, target_khz, &c) == TG_GPU_CLOCK_BAD_STATE);
    assert(!writes && !c.owned);
    reset(); memset(&c, 0, sizeof(c)); target_khz = TG_GPU_OVERCLOCK_KHZ;
    assert(tg_gpu_clock_start(&io, &p, target_khz, &c) == TG_GPU_CLOCK_OK);
    assert(c.target_khz == 768000 && c.measured_khz == 768000);
    assert(c.rail_uv == 1087500 && (vout & 0x7f) == 77);
    assert(tg_gpu_clock_stop(&io, &c) == TG_GPU_CLOCK_OK);
    assert(tg_gpu_clock_start(&io, &p, 1234567, &c) == TG_GPU_CLOCK_BAD_STATE);
    /* Low speed bins: refused before any PMIC/PLL write instead of running under-volted. */
    reset(); memset(&c, 0, sizeof(c)); speedo_raw = 0;
    assert(tg_gpu_clock_start(&io, &p, TG_GPU_FIXED_KHZ, &c) == TG_GPU_CLOCK_RAIL_ERROR);
    assert(!writes && !c.owned && vout == (0x80 | 31));
    reset(); memset(&c, 0, sizeof(c)); speedo_raw = 1700; target_khz = TG_GPU_OVERCLOCK_KHZ;
    assert(tg_gpu_clock_start(&io, &p, target_khz, &c) == TG_GPU_CLOCK_RAIL_ERROR);
    assert(!writes && !c.owned && vout == (0x80 | 31));
    reset(); memset(&c, 0, sizeof(c)); speedo_raw = 1700; /* default profile still runs, at its own voltage */
    assert(tg_gpu_clock_start(&io, &p, TG_GPU_FIXED_KHZ, &c) == TG_GPU_CLOCK_OK);
    assert(c.rail_uv == 1012500 && (vout & 0x7f) == 65 && (dvs & 0x7f) == 65);
    assert(tg_gpu_clock_stop(&io, &c) == TG_GPU_CLOCK_OK);
    /* SEL_VCO read-back lags the write (SwitchGpu 0.12.3): poll, do not fail. */
    reset(); memset(&c, 0, sizeof(c)); sel_vco_hidden_polls = 5;
    assert(tg_gpu_clock_start(&io, &p, TG_GPU_FIXED_KHZ, &c) == TG_GPU_CLOCK_OK);
    assert(tg_gpu_clock_stop(&io, &c) == TG_GPU_CLOCK_OK);
    puts("T210 legacy GPCPLL ordering, counter and unwind tests passed (host model).");
    return 0;
}
