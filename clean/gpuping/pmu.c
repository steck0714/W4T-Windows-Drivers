/* SPDX-License-Identifier: GPL-2.0-only
 * Mode "pmu": the PMU Falcon's DMA-related state right after the GPU is powered on, before anything is loaded into it.
 * Only registers that "dump" already read on the console. The one write is the PMU bit of PMC_ENABLE (put back).
 * Offsets and bit names: Linux drivers/gpu/nova-core/regs.rs (written for newer GPUs; the FBIF block sits at +0xe00 on
 * this PMU, which matches the 12/25 dump). No code or data memory port is touched. */
#include "gpuping.h"

#define BAR0        0x57000000u
#define PMC_ENABLE  (BAR0 + 0x000200u)
#define PMC_PMU     (1u << 13)
#define PMU         (BAR0 + 0x10a000u)
#define MC_INT      0x70019000u
#define SAY(s, v)   io->log(io->ctx, (s), (v))
#define RD(a)       io->read32(io->ctx, (a))

static const struct { const char *name; uint32_t off; } regs[] = {
    { "pmu: CPUCTL", 0x100 }, { "pmu: BOOTVEC", 0x104 }, { "pmu: HWCFG", 0x108 }, { "pmu: DMACTL", 0x10c },
    { "pmu: DMATRFBASE", 0x110 }, { "pmu: DMATRFMOFFS", 0x114 }, { "pmu: DMATRFCMD", 0x118 }, { "pmu: DMATRFFBOFFS", 0x11c },
    { "pmu: HWCFG2", 0x12c }, { "pmu: ITFEN", 0x048 }, { "pmu: instance block", 0x480 }, { "pmu: SCTL", 0x240 },
    { "pmu: FBIF TRANSCFG0", 0xe00 }, { "pmu: FBIF TRANSCFG1", 0xe04 }, { "pmu: FBIF TRANSCFG2", 0xe08 },
    { "pmu: FBIF TRANSCFG3", 0xe0c }, { "pmu: FBIF TRANSCFG4", 0xe10 }, { "pmu: FBIF TRANSCFG5", 0xe14 },
    { "pmu: FBIF TRANSCFG6", 0xe18 }, { "pmu: FBIF TRANSCFG7", 0xe1c }, { "pmu: FBIF CTL", 0xe24 },
};

void gp_pmu_state(const gp_io *io)
{
    uint32_t enable0 = RD(PMC_ENABLE), hwcfg, ctl, dmactl, i, pass;

    SAY("pmu: PMC_ENABLE before", enable0);
    SAY("pmu: MC INTSTATUS before", RD(MC_INT));
    io->write32(io->ctx, PMC_ENABLE, enable0 | PMC_PMU);
    if (!(RD(PMC_ENABLE) & PMC_PMU)) { SAY("pmu: engine did not enable", RD(PMC_ENABLE)); goto out; }
    io->delay_us(io->ctx, 100);
    hwcfg = RD(PMU + 0x108);
    if ((hwcfg >> 16) == 0xbadfu) { SAY("pmu: falcon registers not readable", hwcfg); goto out; }
    for (pass = 0; pass < 2; pass++) {          /* twice, 1 ms apart: see what moves by itself */
        SAY("pmu: pass", pass);
        for (i = 0; i < sizeof(regs) / sizeof(regs[0]); i++) SAY(regs[i].name, RD(PMU + regs[i].off));
        io->delay_us(io->ctx, 1000);
    }
    ctl = RD(PMU + 0xe24);
    dmactl = RD(PMU + 0x10c);
    SAY("pmu: IMEM bytes", (hwcfg & 0x1ffu) << 8);
    SAY("pmu: DMEM bytes", ((hwcfg >> 9) & 0x1ffu) << 8);
    SAY("pmu: DMA requires an instance block", dmactl & 1u);
    SAY("pmu: DMA memory scrubbing", (dmactl >> 1) & 3u);
    SAY("pmu: DMA physical addresses allowed", (ctl >> 7) & 1u);
out:
    io->write32(io->ctx, PMC_ENABLE, enable0);
    SAY("pmu: PMC_ENABLE restored", RD(PMC_ENABLE));
    SAY("pmu: MC INTSTATUS after", RD(MC_INT));
}
