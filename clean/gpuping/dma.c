/* SPDX-License-Identifier: GPL-2.0-only
 * Mode "dma": bind an instance block (in our own RAM) to the PMU Falcon, then move 256 bytes RAM -> DMEM and, only if
 * that worked, 256 bytes DMEM -> RAM. No program is loaded or started. The engine is reset afterwards.
 * Register offsets and order: Linux nouveau (MIT) subdev/pmu/gm200.c (bind_inst, bind_stat), falcon/gm200.c (fw_load),
 * subdev/mmu/vmmgf100.c (instance block words 0x200..0x20c); transfer command bits: falcon/ga102.c.
 * 0.9.12 on the console (12/29): bind acknowledged, but the first transfer never went idle and the MC saw nothing.
 * DMACTL still had "require a context" set. 0.9.13 clears it and allows physical addresses (nouveau falcon/gm200.c,
 * fw_load path without an instance block; nvgpu clears it before PMU boot too).
 * 0.9.13 on the console: same hang, the transfer never went idle. 0.9.14 first enables XBAR / PFB / HUB in
 * PMC_ELPG_ENABLE, as nvgpu gm20b_mc_fb_reset() does before any GPU memory use. Not run on a console yet.
 * 0.9.15 logs a read-only snapshot when a transfer never goes idle.
 * 0.9.16: PMC_ENABLE on the console is 0xC0012020, so XBAR / L2 / PFB / HUB were all off. Turn them on (the four units
 * nvgpu and SwitchGpu treat as the memory path) and enumerate the priv ring again. Also: refuse if the MC translates the
 * GPU through the SMMU, give the FB flush its own page, and block the GPU at the MC before reset if a transfer hangs.
 * 0.9.16 on the console (12/31): stopped before any transfer, because the GPU ASID register reads 0x80000000.
 * 0.9.17: that check was too strict. On GM20B only addresses with bit 34 set go through the SMMU (nouveau
 * iommu_bit = 34, nvgpu), and the pramin mode reads and writes our RAM by physical address with the same ASID
 * value. Keep logging the register, and only use pages below 1 << 34.
 * 0.9.17 on the console (1/1): the PMC_ENABLE bits of XBAR / L2 / PFB / HUB did not stick, and the physical transfer
 * hung as before with no MC error.
 * 0.9.18: one run tries two routes, each after its own GPU power cycle. "virtual" does what SwitchGpu does for its ACR
 * boot: page tables in our RAM, TRANSCFG1 (virtual), 128K big page bit, PDB invalidate, PFIFO on (layout: nvgpu
 * hw_gmmu_gk20a.h). "physical" is the 0.9.17 transfer as a control. Both log a register diff and the GPU MMU fault
 * records around the first transfer. Not run on a console yet.
 * 0.9.19: both routes first do what ruje0504-2/mesa-switch (tegra-x1-wddm, MIT, c1634df; platform/t214_frontend.c,
 * t214_acr.c, core/execute.c; its hardware results are from a Switch Lite) does before it starts the PMU Falcon:
 * LTC state, FB / LTC clock gating off, FB MMU debug pages, PMU clock gating off. Not run on a console yet. */
#include "gpuping.h"

#define BAR0        0x57000000u
#define PMC_ENABLE  (BAR0 + 0x000200u)
#define PMC_PMU     (1u << 13)
#define PMC_ELPG    (BAR0 + 0x00020cu)
#define ELPG_FB     0x20100004u               /* XBAR | PFB | HUB */
#define BAR0_WINDOW (BAR0 + 0x001700u)
#define PRAMIN      (BAR0 + 0x700000u)
#define WINDOW_NCOH (3u << 24)
#define PMU         (BAR0 + 0x10a000u)
#define MC_INT      0x70019000u
#define PMC_MEM     0x2010000cu               /* PMC_ENABLE: XBAR 2, L2 3, PFB 20, HUB 29 (nvgpu hw_mc_gm20b.h) */
#define FB_FLUSH    (BAR0 + 0x070000u)
#define FLUSH_ADDR  (BAR0 + 0x100c10u)        /* sysmem flush page >> 8 (nvgpu gm20b_fb_init_hw) */
#define MC_HOTCTL   0x70019970u
#define MC_HOTSTAT  0x70019974u
#define MC_HOT_GPU  (1u << 2)
#define MC_GPU_ASID 0x70019aacu               /* bit 31: SMMU enabled for addresses with bit 34 set */
#define PMC_FIFO    0x00200100u               /* PFIFO 8 and CE2 21: needed to read the MMU fault records */
#define MMU_CTRL    (BAR0 + 0x100c80u)        /* bit 11: use the PDB's big page size; 23:16 free invalidate slots */
#define INV_PDB     (BAR0 + 0x100cb8u)
#define INV_GO      (BAR0 + 0x100cbcu)
#define FIFO_INTR   (BAR0 + 0x002100u)
#define FAULT_ID    (BAR0 + 0x00259cu)
#define FAULT_REC   (BAR0 + 0x002800u)        /* 16 bytes per unit (nouveau gk104_fifo) */
#define PRIV_SEC    (BAR0 + 0x021434u)        /* nvgpu fuse_opt_priv_sec_en_r() */
#define MMU_DBG     (BAR0 + 0x100cc4u)        /* bit 16: debug mode */
#define MMU_DBG_WR  (BAR0 + 0x100cc8u)        /* page >> 8, video memory aperture */
#define MMU_DBG_RD  (BAR0 + 0x100cccu)
#define SAY(s, v)   io->log(io->ctx, (s), (v))
#define RD(a)       io->read32(io->ctx, (a))
#define WR(a, v)    io->write32(io->ctx, (a), (v))

/* byte offsets inside our 64 KiB page */
#define INST_OFF    0x0000u
#define PD_OFF      0x1000u
#define SRC_OFF     0x2000u
#define DST_OFF     0x3000u
#define FLUSH_OFF   0x4000u
#define SPT_OFF     0x5000u                   /* small page table */
#define PAGE_USED   0x6000u
#define DBGW_OFF    0x6000u                   /* FB MMU debug write / read pages, physical only */
#define DBGR_OFF    0x7000u
#define VA_BASE     0x10000u                  /* GPU virtual address of byte 0 of our page */
#define DMEM_IN     0x100u
#define DMEM_OUT    0x200u
#define WORDS       64u                       /* 256 bytes */
#define CMD_256     (6u << 8)
#define CMD_WRITE   (1u << 5)                 /* DMEM -> memory */
#define CMD_NCOH    (4u << 12)                /* FBIF TRANSCFG4: physical, non-coherent system memory */
#define CMD_VIRT    (1u << 12)                /* FBIF TRANSCFG1: virtual */

static int page_visible(const gp_io *io, volatile uint32_t *p, uint64_t addr)
{
    uint32_t i, match = 0, window = WINDOW_NCOH | (uint32_t)(addr >> 16);

    for (i = 0; i < 16; i++) p[i] = 0x5d3a0000u | i;
    io->sync(io->ctx, p);
    WR(BAR0_WINDOW, window);
    if (RD(BAR0_WINDOW) != window) return 0;
    for (i = 0; i < 16; i++) if (RD(PRAMIN + i * 4) == (0x5d3a0000u | i)) match++;
    SAY("dma: GPU sees words of 16", match);
    return match == 16;
}

static void dmem_write(const gp_io *io, uint32_t off, uint32_t seed)
{
    uint32_t i;
    WR(PMU + 0x1c0, (1u << 24) | off);
    for (i = 0; i < WORDS; i++) WR(PMU + 0x1c4, seed ? seed | i : 0);
}

static uint32_t dmem_match(const gp_io *io, uint32_t off, uint32_t seed)
{
    uint32_t i, match = 0;
    WR(PMU + 0x1c0, (1u << 25) | off);
    for (i = 0; i < WORDS; i++) {
        uint32_t got = RD(PMU + 0x1c4);
        if (i == 0) SAY("dma: DMEM word 0", got);
        if (got == (seed | i)) match++;
    }
    return match;
}

static int bind_wait(const gp_io *io, uint32_t want)
{
    uint32_t n, raw = 0;
    for (n = 0; n < 1000; n++) {
        WR(PMU + 0x200, 0x0000030eu);
        raw = RD(PMU + 0x20c);
        if (((raw >> 12) & 7u) == want) break;
        io->delay_us(io->ctx, 10);
    }
    SAY("dma: bind state wanted", want);
    SAY("dma: bind state register", raw);
    return n < 1000;
}

static void stuck_snapshot(const gp_io *io)
{
    SAY("dma: stuck, falcon IRQSTAT", RD(PMU + 0x008));
    SAY("dma: stuck, falcon IDLESTATE", RD(PMU + 0x04c));
    SAY("dma: stuck, falcon CPUCTL", RD(PMU + 0x100));
    SAY("dma: stuck, falcon DMACTL", RD(PMU + 0x10c));
    SAY("dma: stuck, FBIF CTL", RD(PMU + 0xe24));
    SAY("dma: stuck, PMC_INTR", RD(BAR0 + 0x000100u));
    SAY("dma: stuck, PMC_ELPG_ENABLE", RD(PMC_ELPG));
    SAY("dma: stuck, ring status", RD(BAR0 + 0x120058u));
    SAY("dma: stuck, PFB MMU_CTRL", RD(BAR0 + 0x100c80u));
}

/* Register diff around the first transfer. Only ranges that "dump" / "survey" already read on the console; no IMEM /
 * DMEM port. Two reads before, so that counters and other self-moving registers are left out. */
static const struct { uint32_t base, len; } watch[] = {
    { PMU, 0x180 }, { PMU + 0xe00, 0x100 }, { BAR0 + 0x100c00u, 0x100 }, { BAR0 + 0x17e000u, 0x100 },
    { BAR0 + 0x120000u, 0x100 }, { BAR0 + 0x001100u, 0x100 },
};
#define WATCH_WORDS 448u
static uint32_t before[WATCH_WORDS];
static uint8_t moving[WATCH_WORDS];

static void watch_pass(const gp_io *io, int pass)
{
    uint32_t r, off, k = 0;
    for (r = 0; r < sizeof(watch) / sizeof(watch[0]); r++)
        for (off = 0; off < watch[r].len; off += 4, k++) {
            uint32_t v = RD(watch[r].base + off);
            if (pass == 0) { before[k] = v; moving[k] = 0; }
            else if (pass == 1) moving[k] = v != before[k];
            else if (!moving[k] && v != before[k]) {
                SAY("diff: register", watch[r].base + off);
                SAY("diff: before", before[k]);
                SAY("diff: after", v);
            }
        }
}

static void faults(const gp_io *io)
{
    uint32_t id = RD(FAULT_ID), u;
    SAY("dma: PFIFO INTR0", RD(FIFO_INTR));
    SAY("dma: MMU fault units", id);
    if ((id >> 16) == 0xbadfu) return;
    for (u = 0; u < 32; u++) {
        if (!(id & (1u << u))) continue;
        SAY("dma: fault unit", u);
        SAY("dma: fault inst", RD(FAULT_REC + u * 16));
        SAY("dma: fault address low", RD(FAULT_REC + u * 16 + 4));
        SAY("dma: fault address high", RD(FAULT_REC + u * 16 + 8));
        SAY("dma: fault info", RD(FAULT_REC + u * 16 + 12));
    }
}

/* nouveau gf100_vmm_invalidate(): wait for a slot, select the PDB (target 0), PAGE_ALL, wait until queued. */
static void mmu_invalidate(const gp_io *io, uint64_t pgd)
{
    uint32_t n, st = 0;
    for (n = 0; n < 1000 && !((st = RD(MMU_CTRL)) & 0x00ff0000u); n++) io->delay_us(io->ctx, 5);
    SAY("dma: MMU invalidate slots", st);
    WR(INV_PDB, (uint32_t)(pgd >> 12) << 4);
    WR(INV_GO, 0x80000001u);
    for (n = 0; n < 1000 && !((st = RD(MMU_CTRL)) & 0x8000u); n++) io->delay_us(io->ctx, 5);
    SAY("dma: MMU invalidate status", st);
}

static int transfer(const gp_io *io, uint64_t mem, uint32_t dmem_off, uint32_t cmd, int diff)
{
    uint32_t n, st = 0;
    WR(PMU + 0x110, (uint32_t)(mem >> 8));
    WR(PMU + 0x114, dmem_off);
    WR(PMU + 0x11c, 0);
    WR(MC_INT, RD(MC_INT));                                 /* only errors of this transfer */
    if (diff) { watch_pass(io, 0); io->delay_us(io->ctx, 1000); watch_pass(io, 1); }
    SAY("dma: start transfer, DMATRFCMD", cmd);
    WR(PMU + 0x118, cmd);
    for (n = 0; n < 1000; n++) {
        st = RD(PMU + 0x118);
        if (st & 2u) break;                    /* idle */
        io->delay_us(io->ctx, 10);
    }
    SAY("dma: DMATRFCMD after", st);
    SAY("dma: MC INTSTATUS", RD(MC_INT));
    if (diff) watch_pass(io, 2);
    faults(io);
    if (!(st & 2u)) stuck_snapshot(io);
    return (st & 2u) != 0;
}

static int on_page(const gp_io *io, volatile uint32_t *p, uint64_t addr, int virt)
{
    /* physical: page directory non-coherent, never walked. virtual: video memory + volatile, which is how nvgpu
     * addresses system RAM on this integrated GPU. */
    uint64_t base = (addr + PD_OFF) | (virt ? 4u : 3u);
    uint64_t src = virt ? VA_BASE + SRC_OFF : addr + SRC_OFF, dst = virt ? VA_BASE + DST_OFF : addr + DST_OFF;
    uint32_t sel = virt ? CMD_VIRT : CMD_NCOH;
    uint64_t limit = 0xffffffffffull;
    uint32_t i, match, n;

    for (i = 0; i < PAGE_USED / 4; i++) p[i] = 0;
    if (virt) {                     /* PDE 0 -> small page table (8 byte entries, high word); 4 KiB pages */
        uint64_t spt = addr + SPT_OFF;
        p[PD_OFF / 4 + 1] = (uint32_t)((spt >> 12) << 4) | 5u;
        for (i = 0; i < PAGE_USED / 0x1000u; i++)
            p[SPT_OFF / 4 + (VA_BASE / 0x1000u + i) * 2] = (uint32_t)(((addr >> 12) + i) << 4) | 1u;
    }
    p[0x200 / 4] = (uint32_t)base;
    p[0x204 / 4] = (uint32_t)(base >> 32);
    p[0x208 / 4] = (uint32_t)limit;
    p[0x20c / 4] = (uint32_t)(limit >> 32);
    for (i = 0; i < WORDS; i++) p[SRC_OFF / 4 + i] = 0xd3a10000u | i;
    io->sync(io->ctx, p);

    for (n = 0; n < 1000 && (RD(PMU + 0x10c) & 6u); n++) io->delay_us(io->ctx, 10);
    if (n == 1000) { SAY("dma: memory scrubbing did not finish", RD(PMU + 0x10c)); return 0; }
    dmem_write(io, DMEM_IN, 0);
    dmem_write(io, DMEM_OUT, 0xe5b00000u);

    WR(PMU + 0x048, RD(PMU + 0x048) | 1u);                 /* context interface on */
    SAY("dma: ITFEN", RD(PMU + 0x048));
    WR(PMU + 0xe00, 4); WR(PMU + 0xe04, 0); WR(PMU + 0xe08, 4); WR(PMU + 0xe0c, 5); WR(PMU + 0xe10, 6);
    SAY("dma: FBIF TRANSCFG4", RD(PMU + 0xe10));
    WR(PMU + 0x090, RD(PMU + 0x090) | 0x00010000u);
    SAY("dma: binding instance block", (1u << 30) | (3u << 28) | (uint32_t)(addr >> 12));
    WR(PMU + 0x480, (1u << 30) | (3u << 28) | (uint32_t)(addr >> 12));
    if (!bind_wait(io, 5)) { SAY("dma: bind not acknowledged, no transfer", RD(PMU + 0x0dc)); return 0; }
    WR(PMU + 0x004, 0x00000008u);
    WR(PMU + 0x058, RD(PMU + 0x058) | 2u);
    if (!bind_wait(io, 0)) { SAY("dma: bind did not finish, no transfer", RD(PMU + 0x0dc)); return 0; }
    SAY("dma: instance block bound", RD(PMU + 0x480));

    SAY("dma: DMACTL before", RD(PMU + 0x10c));
    WR(PMU + 0x10c, 0);                                   /* do not wait for a current context */
    if (virt) mmu_invalidate(io, addr + PD_OFF);
    else WR(PMU + 0xe24, RD(PMU + 0xe24) | (1u << 7));    /* FBIF: physical addresses without a context */
    SAY("dma: DMACTL after", RD(PMU + 0x10c));
    SAY("dma: FBIF CTL", RD(PMU + 0xe24));

    if (!transfer(io, src, DMEM_IN, CMD_256 | sel, 1)) { SAY("dma: transfer did not finish", 0); return 1; }
    match = dmem_match(io, DMEM_IN, 0xd3a10000u);
    SAY("dma: RAM -> DMEM words matching (of 64)", match);
    if (match != WORDS) return 0;

    for (i = 0; i < WORDS; i++) p[DST_OFF / 4 + i] = 0;
    io->sync(io->ctx, p);
    if (!transfer(io, dst, DMEM_OUT, CMD_256 | sel | CMD_WRITE, 0)) { SAY("dma: transfer did not finish", 0); return 1; }
    WR(FB_FLUSH, 1);
    for (n = 0; n < 100 && (RD(FB_FLUSH) & 3u); n++) io->delay_us(io->ctx, 10);
    SAY("dma: FB flush", RD(FB_FLUSH));
    io->delay_us(io->ctx, 1000);
    io->sync(io->ctx, p);
    for (i = 0, match = 0; i < WORDS; i++) if (p[DST_OFF / 4 + i] == (0xe5b00000u | i)) match++;
    SAY("dma: DMEM -> RAM words matching (of 64)", match);
    return 0;
}

/* A hung request must not reach RAM later: hold the GPU off at the memory controller (nvgpu / SwitchGpu flush). */
static void mc_block(const gp_io *io, uint32_t ctl0)
{
    uint32_t n;
    WR(MC_HOTCTL, ctl0 | MC_HOT_GPU);
    for (n = 0; n < 500 && !(RD(MC_HOTSTAT) & MC_HOT_GPU); n++) io->delay_us(io->ctx, 10);
    SAY("dma: MC flush status", RD(MC_HOTSTAT));
}

/* FB and LTC setup, mesa-switch tg_gpu_frontend_memory(). All of it is lost with the power cycle that follows. */
static void mem_setup(const gp_io *io)
{
    static const uint32_t gating[][2] = {
        { 0x100d14, 0xfffffffeu }, { 0x100c9c, 0x1fe }, { 0x100d10, 0 }, { 0x100d30, 0 }, { 0x100d3c, 0 },
        { 0x100d48, 0 }, { 0x100c98, 0 }, { 0x17e050, 0xfffffffeu }, { 0x17e35c, 0xfffffffeu }, { 0x17e030, 0 },
        { 0x17e040, 0 }, { 0x17e3e0, 0 }, { 0x17e3c8, 0 },
    };
    uint32_t max = RD(BAR0 + 0x022454u), count = RD(BAR0 + 0x12006cu) & 0x1fu;
    uint32_t cfg = RD(BAR0 + 0x140518u), intr = RD(BAR0 + 0x17e20cu), i;

    SAY("dma: LTC max count", max);
    SAY("dma: LTC active count", count);
    if (!count || count > max || (max >> 16) == 0xbadfu || (cfg >> 16) == 0xbadfu || (intr >> 16) == 0xbadfu) {
        SAY("dma: LTC not readable, memory setup skipped", cfg);
        return;
    }
    WR(BAR0 + 0x17e27cu, count);
    WR(BAR0 + 0x17e000u, count);
    WR(BAR0 + 0x17e318u, cfg | 0x8000u);
    WR(BAR0 + 0x17e20cu, intr & ~0x40300000u);
    for (i = 0; i < sizeof(gating) / sizeof(gating[0]); i++) WR(BAR0 + gating[i][0], gating[i][1]);
    WR(BAR0 + 0x100800u, count);
    SAY("dma: memory setup done, 0x17e27c", RD(BAR0 + 0x17e27cu));
}

void gp_dma_test(const gp_io *io, int virt)
{
    uint32_t enable0 = RD(PMC_ENABLE), window0 = RD(BAR0_WINDOW), elpg0 = RD(PMC_ELPG);
    uint32_t asid = RD(MC_GPU_ASID), hot0 = RD(MC_HOTCTL), flush0, mmu0, dbg0, dbgw0, dbgr0, on;
    int n, i, stuck = 0;

    SAY("dma: route (1 virtual, 0 physical)", (uint32_t)virt);
    SAY("dma: priv security fuse", RD(PRIV_SEC));
    SAY("dma: ELPG_ENABLE before", elpg0);
    SAY("dma: MC SMMU GPU ASID", asid);

    for (n = 0; n < io->npages && io->sync; n++) {
        uint64_t addr = io->pages[n].addr;
        if (!io->pages[n].p || (addr & 0xffffu) || (addr >> 34)) continue;   /* bit 34 selects the SMMU */
        SAY("dma: trying page at", (uint32_t)addr);
        if (!page_visible(io, io->pages[n].p, addr)) continue;
        WR(BAR0_WINDOW, window0);
        WR(PMC_ELPG, elpg0 | ELPG_FB);
        SAY("dma: ELPG_ENABLE with XBAR/PFB/HUB", RD(PMC_ELPG));
        io->delay_us(io->ctx, 100);
        SAY("dma: enabling memory units", enable0 | PMC_MEM);
        WR(PMC_ENABLE, enable0 | PMC_MEM);
        io->delay_us(io->ctx, 100);
        on = RD(PMC_ENABLE);
        SAY("dma: PMC_ENABLE with XBAR/L2/PFB/HUB", on);
        gp_privring_init(io);                               /* the ring has to see the new units */
        flush0 = RD(FLUSH_ADDR);
        SAY("dma: sysmem flush address before", flush0);
        if ((flush0 >> 16) != 0xbadfu) WR(FLUSH_ADDR, (uint32_t)((addr + FLUSH_OFF) >> 8));
        WR(PMC_ENABLE, on & ~(PMC_FIFO | PMC_PMU));         /* nvgpu order: reset PFIFO and CE2 together */
        io->delay_us(io->ctx, 20);
        on |= PMC_FIFO;
        WR(PMC_ENABLE, on);
        io->delay_us(io->ctx, 20);
        SAY("dma: PMC_ENABLE with PFIFO/CE2", RD(PMC_ENABLE));
        WR(FAULT_ID, RD(FAULT_ID));                         /* clear old fault records */
        WR(FIFO_INTR, 0xffffffffu);
        WR(FB_FLUSH, 1);
        for (i = 0; i < 100 && (RD(FB_FLUSH) & 3u); i++) io->delay_us(io->ctx, 5);
        mmu0 = RD(MMU_CTRL);
        if (virt) WR(MMU_CTRL, mmu0 | 0x800u);
        SAY("dma: PFB MMU_CTRL", RD(MMU_CTRL));
        mem_setup(io);
        dbg0 = RD(MMU_DBG); dbgw0 = RD(MMU_DBG_WR); dbgr0 = RD(MMU_DBG_RD);
        SAY("dma: FB MMU debug control before", dbg0);
        WR(MMU_DBG_WR, (uint32_t)((addr + DBGW_OFF) >> 8));
        WR(MMU_DBG_RD, (uint32_t)((addr + DBGR_OFF) >> 8));
        WR(MMU_DBG, dbg0 & ~0x10000u);
        WR(PMC_ENABLE, on | PMC_PMU);
        io->delay_us(io->ctx, 100);
        WR(PMU + 0x17c, 0x3fffeu); WR(PMU + 0xa74, 0x7ffeu); /* PMU clock gating off */
        WR(PMU + 0xe74, 0xfu); WR(PMU + 0xa70, 0);
        if ((RD(PMU + 0x108) >> 16) == 0xbadfu) SAY("dma: falcon registers not readable", RD(PMU + 0x108));
        else stuck = on_page(io, io->pages[n].p, addr, virt);
        if (stuck) mc_block(io, hot0);
        WR(PMC_ENABLE, on & ~PMC_PMU);                      /* reset the engine before the page is freed */
        io->delay_us(io->ctx, 100);
        if ((flush0 >> 16) != 0xbadfu) WR(FLUSH_ADDR, flush0);
        WR(MMU_DBG_WR, dbgw0); WR(MMU_DBG_RD, dbgr0); WR(MMU_DBG, dbg0);
        if (virt) WR(MMU_CTRL, mmu0);
        break;
    }
    if (n >= io->npages || !io->sync) SAY("dma: no page the GPU can read, nothing tried", (uint32_t)io->npages);
    WR(BAR0_WINDOW, window0);
    WR(PMC_ENABLE, enable0);
    SAY("dma: PMC_ENABLE restored", RD(PMC_ENABLE));
    WR(PMC_ELPG, elpg0);
    SAY("dma: ELPG_ENABLE restored", RD(PMC_ELPG));
    if (stuck) WR(MC_HOTCTL, hot0);
    SAY("dma: MC INTSTATUS after", RD(MC_INT));
}
