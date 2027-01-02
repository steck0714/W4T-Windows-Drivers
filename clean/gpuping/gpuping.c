/* SPDX-License-Identifier: GPL-2.0-only
 * See gpuping.h. The power sequence follows drivers/t210-icosa/drivers/TegraGpu/platform/t210_power.c
 * (branch test, GPL-2.0-only). Provenance: ../PROVENANCE-ja.md */
#include "gpuping.h"

#define HIDREV          0x70000804u
#define CLK_ENB_H       0x60006014u   /* bit15 = I2C5 */
#define CLK_ENB_X       0x60006280u
#define CLK_ENB_X_SET   0x60006284u
#define CLK_ENB_X_CLR   0x60006288u
#define RST_X           0x6000628cu
#define RST_X_SET       0x60006290u
#define RST_X_CLR       0x60006294u
#define PLLP_OUT5       0x6000667cu
#define GPU_RG_CNTRL    0x7000e6d4u   /* bit0 = clamp */
#define GPU_BOOT_0      0x57000000u
#define GPU_BITS        ((1u << 24) | (1u << 29))   /* GPU clock gate, GPU reference clock */
#define GPU_RST         (1u << 24)
#define PLLP_OUT5_204M  0x02070000u
#define PLLP_OUT5_MASK  0xff070000u

#define RAIL            0x1c          /* MAX77621 feeding the GPU */
#define RAIL_VOUT       0x00          /* bit7 = enable, bits6:0 = 606.25 mV + 6.25 mV * code */
#define RAIL_DVS        0x01          /* second voltage slot, same encoding */
#define RAIL_CTRL1      0x02
#define RAIL_CTRL2      0x03
#define RAIL_ID1        0x04
#define RAIL_CTRL1_RUN  0xb0          /* values the existing driver and hekate use while the rail is in use */
#define RAIL_CTRL2_RUN  0xc1
#define PMIC            0x3c          /* MAX77620 */
#define PMIC_GPIO6      0x3c          /* rail EN pin */
#define PMIC_AME        0x40
#define GPIO_OUT_HIGH   0x09          /* push-pull, output, drive 1 */

/* GPU registers (offsets from BOOT_0). Sources: envytools rnndb/docs and nouveau (see ../PROVENANCE-ja.md). */
#define BAR0            GPU_BOOT_0
#define PMC_ENABLE      (BAR0 + 0x000200u)
#define PMC_ENABLE_PMU  (1u << 13)
#define PMC_ENABLE_GR   (1u << 12)
#define PMC_ENABLE_CE2  (1u << 21)             /* reset bit of the only copy engine in this console's PTOP */
#define BAR0_WINDOW     (BAR0 + 0x001700u)     /* PBUS: bits 23:0 = address >> 16, bits 25:24 = target */
#define PRAMIN          (BAR0 + 0x700000u)
#define WINDOW_SYSMEM_NCOH (3u << 24)
#define PTOP_INFO       (BAR0 + 0x022700u)    /* 64 words describing the engines */
#define PMU             (BAR0 + 0x10a000u)    /* Falcon of the power management unit */
#define FECS            (BAR0 + 0x409000u)    /* graphics front end Falcon */
#define GPCCS           (BAR0 + 0x41a000u)    /* per-cluster graphics Falcon */
#define FLCN_UC_CTRL    (base + 0x100)         /* bit1 start, bit4 stopped, bit6 start via +0x130 */
#define FLCN_ENTRY      (base + 0x104)
#define FLCN_CAPS       (base + 0x108)
#define FLCN_DMACTL     (base + 0x10c)         /* bits 2:1 = memory scrubbing */
#define FLCN_CAPS2      (base + 0x12c)         /* bits 3:0 = Falcon version */
#define FLCN_UC_CTRL_A  (base + 0x130)
#define FLCN_IMEMC      (base + 0x180)
#define FLCN_IMEMD      (base + 0x184)
#define FLCN_IMEMT      (base + 0x188)
#define FLCN_DMEMC      (base + 0x1c0)
#define FLCN_DMEMD      (base + 0x1c4)
#define FLCN_SCTL       (base + 0x240)         /* security status, logged only */
#define PING_IN         0x11112222u
#define PING_ADD        0x57344321u

/* falcon_ping.asm, fuc5 encoding */
static const uint8_t ping_code[] = { 0x01, 0x00, 0x98, 0x12, 0x00, 0x43, 0x21, 0x43, 0xf1, 0x33, 0x34, 0x57,
                                     0xbc, 0x23, 0x20, 0xb5, 0x12, 0x01, 0xf8, 0x02 };

/* falcon_mmio.asm, fuc5 encoding */
static const uint8_t mmio_code[] = {
    0x00, 0x00, 0x49, 0x00, 0x42, 0xcf, 0x98, 0x00, 0xb5, 0x08, 0x02, 0x98,
    0x01, 0x00, 0x02, 0x10, 0x98, 0x23, 0x00, 0x98, 0x24, 0x01, 0x85, 0x00,
    0xcc, 0x00, 0xf0, 0x53, 0x01, 0xf6, 0x54, 0x00, 0xf0, 0x39, 0x1f, 0x85,
    0x00, 0xca, 0x00, 0xf0, 0x53, 0x01, 0xf6, 0x53, 0x00, 0x46, 0x00, 0x40,
    0xcf, 0x57, 0x00, 0xc8, 0x78, 0x1f, 0xf4, 0x0b, 0x09, 0xb6, 0x62, 0x01,
    0xf4, 0x1b, 0xf4, 0x46, 0x00, 0x01, 0xb6, 0x62, 0x01, 0xf4, 0x1b, 0xfd,
    0x89, 0x00, 0xcb, 0x00, 0xf0, 0x93, 0x01, 0xcf, 0x98, 0x00, 0xb5, 0x28,
    0x02, 0xb5, 0x27, 0x03, 0xb6, 0x20, 0x10, 0x98, 0x09, 0x01, 0xb6, 0x90,
    0x01, 0xb5, 0x09, 0x01, 0xb6, 0x12, 0x01, 0xf4, 0x1b, 0xa9, 0xf8, 0x02
};
#define MMIO_WRITE      0x40000000u

/* Register offsets from BOOT_0 that each Falcon is asked to reach; MMIO_WRITE marks a write of .value.
 * The only writes go to CC_SCRATCH registers, which exist to hold scratch values. */
typedef struct { uint32_t cmd, value; } mmio_op;
static const mmio_op fecs_ops[] = {
    { 0x000000, 0 },                                                    /* BOOT_0, outside graphics */
    { 0x409604, 0 },                                                    /* cluster counts */
    { 0x409800 | MMIO_WRITE, 0x57344321 }, { 0x409800, 0 },             /* FECS scratch */
    { 0x400700, 0 },                                                    /* graphics status */
    { 0x502608, 0 },                                                    /* cluster 0 core count */
    { 0x502800 | MMIO_WRITE, 0x13572468 }, { 0x502800, 0 },             /* cluster 0 GPCCS scratch */
    { 0x009400, 0 }, { 0x009410, 0 },                                   /* PTIMER TIME_0 / TIME_1: outside graphics, should count */
    { 0x000200, 0 },                                                    /* PMC_ENABLE seen from inside */
    { 0x400100, 0 }, { 0x400500, 0 },                                   /* PGRAPH interrupt / FIFO control, read only */
    { 0x400080, 0 }, { 0x400088, 0 }, { 0x504038, 0 },                  /* seen non-zero by the host in survey (12/20): window vs host */
    /* new blocks, read only: how far does a Falcon see inside graphics? Each host read is logged first, so no other mode has to run before this. */
    { 0x405000, 0 }, { 0x410000, 0 }, { 0x501000, 0 }, { 0x503000, 0 },
};
static const mmio_op gpccs_ops[] = {
    { 0x000000, 0 },
    { 0x41a800 | MMIO_WRITE, 0x24681357 }, { 0x41a800, 0 },             /* GPCCS scratch, address as nouveau uses it */
    { 0x502800, 0 }, { 0x502608, 0 },
    { 0x009400, 0 },                                                    /* PTIMER from the per-cluster Falcon */
    { 0x500380, 0 }, { 0x504038, 0 }, { 0x400080, 0 },                  /* GPC0 / TPC0 / PGRAPH, window vs host */
    { 0x405000, 0 }, { 0x410000, 0 }, { 0x501000, 0 }, { 0x503000, 0 },
};

#define PTIMER_TIME_0   (BAR0 + 0x009400u)    /* free running ns counter, low word */
#define PTIMER_TIME_1   (BAR0 + 0x009410u)    /* high word */
#define PRIRING_STATUS  (BAR0 + 0x120058u)    /* ring start status, 0 after privring.c */
#define PMC_ENABLE_PFIFO (1u << 8)
#define MC_FLUSH_CTRL   0x70019970u           /* memory controller flush, as GpuProbe logs it */
#define MC_FLUSH_STATUS 0x70019974u

#define SAY(s, v) io->log(io->ctx, (s), (v))
#define RD(a)     io->read32(io->ctx, (a))
#define WR(a, v)  io->write32(io->ctx, (a), (v))
#define US(n)     io->delay_us(io->ctx, (n))

static int i2c_set(const gp_io *io, uint8_t dev, uint8_t reg, uint8_t v)
{
    uint8_t back = (uint8_t)~v;
    if (io->i2c_write(io->ctx, dev, reg, v) || io->i2c_read(io->ctx, dev, reg, &back)) return -1;
    /* GPIO bit2 is the pin level, not something we write */
    if (dev == PMIC && reg == PMIC_GPIO6) return ((back ^ v) & 0x0b) ? -1 : 0;
    return back == v ? 0 : -1;
}

static int rail_code_ok(uint8_t v)     /* 0.95..1.00 V */
{
    return (v & 0x7f) >= 0x37 && (v & 0x7f) <= 0x3f;
}

static int check(const gp_io *io, uint32_t addr, uint32_t mask, uint32_t want)
{
    US(2);
    return (RD(addr) & mask) == want ? 0 : -1;
}

/* Read only. Unpowered or unreachable units normally answer 0xbadfxxxx; that is logged, not treated as an error. */
static void inventory(const gp_io *io)
{
    uint32_t i, v;
    SAY("inventory: reading GPU registers", BAR0);
    SAY("PMC_ENABLE", RD(PMC_ENABLE));
    for (i = 0; i < 64; i++) {
        v = RD(PTOP_INFO + i * 4);
        if (v) { SAY("PTOP index", i); SAY("PTOP value", v); }
    }
}

/* Returns 0 if our program ran and left the right answer. Restores PMC_ENABLE; the caller then cuts power. */
static int falcon_ping(const gp_io *io, uint32_t base, uint32_t engine)
{
    uint32_t enable0 = RD(PMC_ENABLE), v, i, k, in, out;
    int ok = -1;

    SAY("falcon: target", base);
    SAY("falcon: enable engine", enable0 | engine);
    WR(PMC_ENABLE, enable0 | engine);
    v = RD(PMC_ENABLE);
    if (!(v & engine)) { SAY("falcon: engine did not enable", v); goto out; }
    for (i = 0; i < 1000 && (RD(FLCN_DMACTL) & 6u); i++) US(10);
    SAY("falcon: reading registers", base);
    SAY("falcon DMACTL", RD(FLCN_DMACTL));
    SAY("falcon CAPS", RD(FLCN_CAPS));
    SAY("falcon CAPS2", v = RD(FLCN_CAPS2));
    SAY("falcon SCTL", RD(FLCN_SCTL));
    SAY("falcon UC_CTRL", RD(FLCN_UC_CTRL));
    if ((v >> 16) == 0xbadfu || (v & 0xfu) < 5u || (v & 0xfu) > 6u || i == 1000) {
        SAY("falcon: not a ready v5/v6, not loading", v);
        goto out;
    }

    SAY("falcon: load our program, bytes", (uint32_t)sizeof(ping_code));
    WR(FLCN_IMEMC, 1u << 24);                /* address 0, auto increment */
    WR(FLCN_IMEMT, 0);                       /* virtual page 0 */
    for (i = 0; i < 64; i++) {               /* a whole 256 byte page */
        v = 0;
        for (k = 0; k < 4; k++)
            if (i * 4 + k < sizeof(ping_code)) v |= (uint32_t)ping_code[i * 4 + k] << (8 * k);
        WR(FLCN_IMEMD, v);
    }
    WR(FLCN_DMEMC, 1u << 24);
    WR(FLCN_DMEMD, PING_IN);
    WR(FLCN_DMEMD, 0);
    WR(FLCN_DMACTL, 0);
    WR(FLCN_ENTRY, 0);
    SAY("falcon: start", 0);
    if (RD(FLCN_UC_CTRL) & (1u << 6)) WR(FLCN_UC_CTRL_A, 2u);
    else WR(FLCN_UC_CTRL, 2u);
    for (i = 0; i < 1000 && !(RD(FLCN_UC_CTRL) & (1u << 4)); i++) US(10);
    SAY("falcon UC_CTRL after", RD(FLCN_UC_CTRL));
    WR(FLCN_DMEMC, 1u << 25);
    in = RD(FLCN_DMEMD);
    out = RD(FLCN_DMEMD);
    SAY("falcon D[0]", in);
    SAY("falcon D[4]", out);
    if (in == PING_IN && out == PING_IN + PING_ADD) { ok = 0; SAY("falcon: OUR PROGRAM RAN", out); }
out:
    WR(PMC_ENABLE, enable0);
    SAY("falcon: PMC_ENABLE restored", RD(PMC_ENABLE));
    return ok;
}

/* Run falcon_mmio.asm with the given list and log, for each register, what the Falcon got and what we read directly.
 * Returns 0 if the program finished the whole list and its I[] self check matched. */
static int falcon_mmio(const gp_io *io, uint32_t base, const mmio_op *ops, uint32_t n)
{
    uint32_t enable0 = RD(PMC_ENABLE), v, i, k, caps, done, self;
    int ok = -1;

    SAY("mmio: falcon", base);
    WR(PMC_ENABLE, enable0 | PMC_ENABLE_GR);
    for (i = 0; i < 1000 && (RD(FLCN_DMACTL) & 6u); i++) US(10);
    v = RD(FLCN_CAPS2);
    if ((v >> 16) == 0xbadfu || (v & 0xfu) < 5u || (v & 0xfu) > 6u || i == 1000) {
        SAY("mmio: not a ready v5/v6, not loading", v);
        goto out;
    }
    caps = RD(FLCN_CAPS);
    for (k = 0; k < n; k++) {
        SAY("mmio: host reading", BAR0 + (ops[k].cmd & ~MMIO_WRITE));
        SAY("mmio: host read before", RD(BAR0 + (ops[k].cmd & ~MMIO_WRITE)));
    }

    WR(FLCN_IMEMC, 1u << 24);
    WR(FLCN_IMEMT, 0);
    for (i = 0; i < 64; i++) {
        v = 0;
        for (k = 0; k < 4; k++)
            if (i * 4 + k < sizeof(mmio_code)) v |= (uint32_t)mmio_code[i * 4 + k] << (8 * k);
        WR(FLCN_IMEMD, v);
    }
    WR(FLCN_DMEMC, 1u << 24);
    WR(FLCN_DMEMD, n);
    for (i = 0; i < 3; i++) WR(FLCN_DMEMD, 0);
    for (k = 0; k < n; k++) {
        WR(FLCN_DMEMD, ops[k].cmd);
        WR(FLCN_DMEMD, ops[k].value);
        WR(FLCN_DMEMD, 0);
        WR(FLCN_DMEMD, 0);
    }
    WR(FLCN_DMACTL, 0);
    WR(FLCN_ENTRY, 0);
    SAY("mmio: start", n);
    if (RD(FLCN_UC_CTRL) & (1u << 6)) WR(FLCN_UC_CTRL_A, 2u);
    else WR(FLCN_UC_CTRL, 2u);
    for (i = 0; i < 20000 && !(RD(FLCN_UC_CTRL) & (1u << 4)); i++) US(10);
    SAY("mmio: UC_CTRL after", RD(FLCN_UC_CTRL));

    WR(FLCN_DMEMC, 1u << 25);
    (void)RD(FLCN_DMEMD);
    done = RD(FLCN_DMEMD);
    self = RD(FLCN_DMEMD);
    (void)RD(FLCN_DMEMD);
    SAY("mmio: entries finished", done);
    SAY("mmio: CAPS read by the program", self);
    SAY("mmio: CAPS read by the host", caps);
    for (k = 0; k < n; k++) {
        uint32_t cmd = RD(FLCN_DMEMD), val = RD(FLCN_DMEMD), got = RD(FLCN_DMEMD), ctrl = RD(FLCN_DMEMD);
        SAY((cmd & MMIO_WRITE) ? "mmio WRITE register" : "mmio read register", cmd & ~MMIO_WRITE);
        if (cmd & MMIO_WRITE) SAY("   value written", val);
        else SAY("   falcon got", got);
        SAY("   MMIO_CTRL after", ctrl);
        SAY("   host now reads", RD(BAR0 + (cmd & ~MMIO_WRITE)));
    }
    if (done == n && self == caps) ok = 0;
out:
    WR(PMC_ENABLE, enable0);
    return ok;
}

/* Log every register in [base, base+len) that is neither zero nor a 0xbadf error. Registers only: the code and data
 * ports (+0x180..+0x1ff) and the FIFO data register are skipped, so no program memory is ever read out. */
static void dump_block(const gp_io *io, const char *name, uint32_t base, uint32_t len)
{
    static const char hex[] = "0123456789abcdef";
    char line[] = "reg 00000000";
    uint32_t off, v, a, i, errors = 0;

    for (off = 0; off < len; off += 4) {
        if ((off & 0xff) == 0) SAY(name, base + off);       /* printed first: a hang is within this 256 bytes */
        if (off == 0x64 || (off >= 0x180 && off < 0x200)) continue;
        a = base + off;
        v = RD(a);
        if ((v >> 16) == 0xbadfu) { if (!errors++) SAY("first error value", v); continue; }
        if (!v) continue;
        for (i = 0; i < 8; i++) line[4 + i] = hex[(a >> (28 - 4 * i)) & 0xf];
        SAY(line, v);
    }
    SAY("error reads in block", errors);
}

static void dump(const gp_io *io)
{
    uint32_t enable0 = RD(PMC_ENABLE);

    dump_block(io, "dump PMC", BAR0, 0x400);
    WR(PMC_ENABLE, enable0 | PMC_ENABLE_PMU);
    US(100);
    dump_block(io, "dump PMU falcon", PMU, 0x1000);
    WR(PMC_ENABLE, enable0);
    SAY("dump: PMC_ENABLE restored", RD(PMC_ENABLE));
    /* Graphics Falcons are not enabled here; last, so that a hang loses nothing above. */
    dump_block(io, "dump FECS falcon", BAR0 + 0x409000u, 0x400);
    dump_block(io, "dump GPCCS falcon", BAR0 + 0x41a000u, 0x400);
    /* Again with the ring up and graphics enabled (without them GPCCS answers only errors). */
    gp_privring_init(io);
    enable0 = RD(PMC_ENABLE);
    WR(PMC_ENABLE, enable0 | PMC_ENABLE_GR);
    US(100);
    dump_block(io, "dump FECS falcon (ring up)", BAR0 + 0x409000u, 0x400);
    dump_block(io, "dump GPCCS falcon (ring up)", BAR0 + 0x41a000u, 0x400);
    WR(PMC_ENABLE, enable0);
    SAY("dump: PMC_ENABLE restored", RD(PMC_ENABLE));
}

/* Like dump_block, but for ordinary register blocks: no offsets are skipped (those are Falcon code/data ports) and
 * every non-zero, non-0xbadf value is logged. The start of each 256 bytes is logged first, so a hang is located. */
static void scan_block(const gp_io *io, const char *name, uint32_t base, uint32_t len)
{
    static const char hex[] = "0123456789abcdef";
    char line[] = "reg 00000000";
    uint32_t off, v, a, i, errors = 0;

    for (off = 0; off < len; off += 4) {
        if ((off & 0xff) == 0) SAY(name, base + off);
        a = base + off;
        v = RD(a);
        if ((v >> 16) == 0xbadfu || (v >> 16) == 0xbad0u) { if (!errors++) SAY("first error value", v); continue; }
        if (!v) continue;
        for (i = 0; i < 8; i++) line[4 + i] = hex[(a >> (28 - 4 * i)) & 0xf];
        SAY(line, v);
    }
    SAY("error reads in block", errors);
}

/* What survey() scans. To look at another region, add one line: { name, offset from BOOT_0, length, PMC_ENABLE bits to set }.
 * Keep unsure or possibly gated blocks at the END: a hang loses everything after it, and the log shows which block it was.
 * All reads; the only write for these blocks is the PMC_ENABLE bits in the last column (restored afterwards). */
typedef struct { const char *name; uint32_t base, len, enable; } survey_block;
static const survey_block survey_blocks[] = {
    { "scan PRI ring",                0x120000, 0x100, 0 },
    { "scan PRI ring (gpc/fbp)",      0x122000, 0x100, 0 },
    { "scan PBUS",                    0x001000, 0x400, 0 },
    { "scan PFB / MC",                0x100000, 0x400, 0 },
    { "scan LTC",                     0x17e000, 0x100, 0 },
    { "scan PTHERM",                  0x020000, 0x200, 0 },
    { "scan PFUSE (read only)",       0x021000, 0x200, 0 },
    { "scan PCLOCK / PLLs",           0x137000, 0x400, 0 },
    { "scan PFIFO (engine disabled)", 0x002000, 0x400, 0 },
    { "scan PBDMA",                   0x040000, 0x200, 0 },
    { "scan PFIFO (engine enabled)",  0x002000, 0x400, PMC_ENABLE_PFIFO },
    { "scan PBDMA (PFIFO enabled)",   0x040000, 0x200, PMC_ENABLE_PFIFO },   /* 12/20: all errors while PFIFO was off */
    { "scan PRAMIN window",           0x700000, 0x100, PMC_ENABLE_PFIFO },
    { "scan PGRAPH",                  0x400000, 0x400, PMC_ENABLE_GR },
    { "scan GPC broadcast",           0x418000, 0x400, PMC_ENABLE_GR },
    { "scan GPC0",                    0x500000, 0x400, PMC_ENABLE_GR },
    { "scan GPC0 TPC0",               0x504000, 0x400, PMC_ENABLE_GR },
    { "scan GPC0 TPC1",               0x504800, 0x400, PMC_ENABLE_GR },      /* TPC stride 0x800; GM20B reports 2 TPCs */
    { "scan GPC0 (0x500400)",         0x500400, 0x400, PMC_ENABLE_GR },      /* 0.9.3: more of the GPC0 unit */
    { "scan GPC0 (0x502000)",         0x502000, 0x400, PMC_ENABLE_GR },
    { "scan GPC0 (0x502400)",         0x502400, 0x400, PMC_ENABLE_GR },
    { "scan GPC0 TPC0 (0x504400)",    0x504400, 0x400, PMC_ENABLE_GR },
    { "scan PGRAPH (cont.)",          0x400400, 0x400, PMC_ENABLE_GR },
    { "scan PGRAPH front end",        0x404000, 0x400, PMC_ENABLE_GR },
    { "scan PGRAPH 0x406000",         0x406000, 0x400, PMC_ENABLE_GR },
    { "scan PGRAPH 0x407000",         0x407000, 0x400, PMC_ENABLE_GR },
    { "scan PGRAPH 0x408000",         0x408000, 0x400, PMC_ENABLE_GR },
    { "scan PFB MMU",                 0x100c00, 0x400, 0 },                  /* 0x100000-0x1003ff were all 0xBADF1100 */
    { "scan copy engine 0",           0x104000, 0x400, 0 },      /* enable bit not confirmed: last on purpose */
    { "scan FBPA",                    0x9a0000, 0x200, 0 },      /* likewise */
    /* Added after the 0.9.2 logs; none of these has run on the console yet. */
    { "scan PGRAPH 0x405000",         0x405000, 0x400, PMC_ENABLE_GR },
    { "scan PGRAPH 0x410000",         0x410000, 0x400, PMC_ENABLE_GR },
    { "scan GPC0 (0x501000)",         0x501000, 0x400, PMC_ENABLE_GR },
    { "scan GPC0 (0x503000)",         0x503000, 0x400, PMC_ENABLE_GR },
    /* PTOP (3-info.txt): 0x8000000F = engine type 3 (COPY2), 0x001060DD = registers at 0x106000,
     * 0x8403AA3E = reset bit 21, which is clear in PMC_ENABLE 0xC0012020. */
    { "scan copy engine 2",           0x106000, 0x400, PMC_ENABLE_CE2 },
};

/* Which other Falcons answer? Three control registers each, never the code / data ports. No engine is enabled, so
 * an error value means "absent or disabled", not proof of absence. Unit names at these offsets are unconfirmed. */
static const uint32_t falcon_probe[] = { 0x084000, 0x085000, 0x086000, 0x087000, 0x110000, 0x840000 };

static void probe_falcons(const gp_io *io)
{
    static const uint32_t regs[] = { 0x100, 0x108, 0x12c };
    uint32_t i, k, a;

    for (i = 0; i < sizeof(falcon_probe) / sizeof(falcon_probe[0]); i++)
        for (k = 0; k < sizeof(regs) / sizeof(regs[0]); k++) {
            a = BAR0 + falcon_probe[i] + regs[k];
            SAY("probe: reading", a);
            SAY("probe: value", RD(a));
        }
}

static uint64_t ptimer(const gp_io *io)
{
    uint32_t hi, lo, again = RD(PTIMER_TIME_1), i = 0;
    do { hi = again; lo = RD(PTIMER_TIME_0); again = RD(PTIMER_TIME_1); } while (hi != again && ++i < 4);
    return ((uint64_t)again << 32) | lo;
}

/* PTIMER rate measured against the ARM generic timer, three runs of about 1 s each. */
static void ptimer_rate(const gp_io *io)
{
    uint64_t p, c, dp, dc;
    uint32_t i;

    if (!io->ticks || !io->tick_hz) { SAY("ptimer: no ARM timer, skipped", 0); return; }
    SAY("ptimer: ARM timer frequency (Hz)", io->tick_hz);
    for (i = 0; i < 3; i++) {
        c = io->ticks(io->ctx); p = ptimer(io);
        US(1000000);
        dc = io->ticks(io->ctx) - c; dp = ptimer(io) - p;
        SAY("ptimer: ARM ticks", (uint32_t)dc);
        SAY("ptimer: PTIMER delta low", (uint32_t)dp);
        SAY("ptimer: PTIMER delta high", (uint32_t)(dp >> 32));
        if (dc) SAY("ptimer: PTIMER rate (kHz)", (uint32_t)(dp * io->tick_hz / dc / 1000u));
    }
}

/* Point the PRAMIN window at a RAM page of our own and compare what the GPU sees with what the CPU wrote.
 * Only if all 16 words match (so the window really is our page), write 16 words the other way and read them with the
 * CPU. The window register is put back. */
static void pramin_test(const gp_io *io)
{
    uint32_t old, want, got, i, match = 0;

    if (!io->test_page || (io->test_page_addr & 0xffffu) || (io->test_page_addr >> 40)) {
        SAY("pramin: no usable test page, skipped", 0);
        return;
    }
    old = RD(BAR0_WINDOW);
    want = WINDOW_SYSMEM_NCOH | (uint32_t)(io->test_page_addr >> 16);
    SAY("pramin: BAR0_WINDOW before", old);
    SAY("pramin: BAR0_WINDOW write", want);
    WR(BAR0_WINDOW, want);
    got = RD(BAR0_WINDOW);
    SAY("pramin: BAR0_WINDOW read back", got);
    if (got == want) {
        for (i = 0; i < 16; i++) {
            SAY("pramin: reading", PRAMIN + i * 4);
            got = RD(PRAMIN + i * 4);
            SAY("pramin: value", got);
            if (got == io->test_page[i]) match++;
        }
        SAY("pramin: words matching RAM (of 16)", match);
    }
    if (match == 16 && io->page_sync) {
        SAY("pramin: GPU writes our page at offset", 0x1000);
        for (i = 0; i < 16; i++) WR(PRAMIN + 0x1000 + i * 4, 0xc0de0000u | i);
        for (i = 0, match = 0; i < 16; i++) if (RD(PRAMIN + 0x1000 + i * 4) == (0xc0de0000u | i)) match++;
        SAY("pramin: GPU reads back its writes (of 16)", match);
        US(1000);
        io->page_sync(io->ctx);
        for (i = 0, match = 0; i < 16; i++) {
            got = io->test_page[0x400 + i];
            SAY("pramin: CPU sees", got);
            if (got == (0xc0de0000u | i)) match++;
        }
        SAY("pramin: CPU sees GPU writes (of 16)", match);
    }
    WR(BAR0_WINDOW, old);
    SAY("pramin: BAR0_WINDOW restored", RD(BAR0_WINDOW));
}

/* Read only. The PRI ring has been started by the caller. Order: always-on units first, then units that need an
 * engine enable bit; PGRAPH and the cluster come last and only while PMC_ENABLE has the graphics bit, so that
 * a hang loses nothing above it. PMC_ENABLE is put back at the end. */
/* All three copy engines the same way: one read with nothing enabled, then only that engine's bit and a scan.
 * CE2 (0x106000, bit 21) is the one in this console's PTOP, so it goes first as the reference. The CE0 / CE1 bits
 * (6 / 7) are those of an earlier chip generation, from memory, unconfirmed; nouveau lists only CE2 for GM20B. Very last: a hang loses nothing. */
static void ce_probe(const gp_io *io)
{
    static const struct { const char *name; uint32_t base, bit; } ce[] = {
        { "ce2: scan", 0x106000, 21 }, { "ce0: scan", 0x104000, 6 }, { "ce1: scan", 0x105000, 7 },
    };
    uint32_t enable0 = RD(PMC_ENABLE), i;

    for (i = 0; i < sizeof(ce) / sizeof(ce[0]); i++) {
        SAY("ce: reading with nothing enabled", BAR0 + ce[i].base);
        SAY("ce: value", RD(BAR0 + ce[i].base));
        SAY("ce: enable bit", ce[i].bit);
        WR(PMC_ENABLE, enable0 | (1u << ce[i].bit));
        US(100);
        SAY("ce: PMC_ENABLE read back", RD(PMC_ENABLE));
        scan_block(io, ce[i].name, BAR0 + ce[i].base, 0x400);
        WR(PMC_ENABLE, enable0);
        SAY("ce: PMC_ENABLE restored", RD(PMC_ENABLE));
    }
}

static void survey(const gp_io *io)
{
    uint32_t enable0 = RD(PMC_ENABLE), t0, t1, u0, u1, last = 0, i;

    SAY("survey: PMC_ENABLE", enable0);
    SAY("survey: PRI ring status", RD(PRIRING_STATUS));
    SAY("survey: CAR RST_X", RD(RST_X));
    SAY("survey: CAR CLK_ENB_X", RD(CLK_ENB_X));
    SAY("survey: CAR PLLP_OUT5", RD(PLLP_OUT5));
    SAY("survey: PMC GPU_RG_CNTRL (clamp)", RD(GPU_RG_CNTRL));
    SAY("survey: MC flush ctrl", RD(MC_FLUSH_CTRL));
    SAY("survey: MC flush status", RD(MC_FLUSH_STATUS));

    /* PTIMER: two reads 1 ms apart; a changing value shows the GPU clock domain is running */
    t0 = RD(PTIMER_TIME_0); t1 = RD(PTIMER_TIME_1);
    US(1000);
    u0 = RD(PTIMER_TIME_0); u1 = RD(PTIMER_TIME_1);
    SAY("survey: PTIMER TIME_0 first", t0);
    SAY("survey: PTIMER TIME_1 first", t1);
    SAY("survey: PTIMER TIME_0 after 1 ms", u0);
    SAY("survey: PTIMER TIME_1 after 1 ms", u1);
    SAY("survey: PTIMER TIME_0 delta", u0 - t0);
    t0 = RD(PTIMER_TIME_0); US(10000); u0 = RD(PTIMER_TIME_0);
    SAY("survey: PTIMER TIME_0 delta over 10 ms", u0 - t0);
    t0 = RD(PTIMER_TIME_0); US(100000); u0 = RD(PTIMER_TIME_0);
    SAY("survey: PTIMER TIME_0 delta over 100 ms", u0 - t0);

    ptimer_rate(io);

    for (i = 0; i < sizeof(survey_blocks) / sizeof(survey_blocks[0]); i++) {
        if (survey_blocks[i].enable != last) {           /* PMC_ENABLE bits this block needs, on top of the saved value */
            WR(PMC_ENABLE, enable0 | survey_blocks[i].enable);
            US(100);
            last = survey_blocks[i].enable;
        }
        scan_block(io, survey_blocks[i].name, BAR0 + survey_blocks[i].base, survey_blocks[i].len);
    }
    WR(PMC_ENABLE, enable0);
    SAY("survey: PMC_ENABLE restored", RD(PMC_ENABLE));
    probe_falcons(io);      /* least certain steps last */
    pramin_test(io);
    ce_probe(io);
}

/* ---- mc: what does the memory controller say when the GPU reads RAM? ------------------------------------------
 * The 12/20 and 12/25 soc logs show a latched MC error: INTSTATUS 0x40, ERR_STATUS 0x20000058. By Linux's tables that is
 * "EMEM decode error, read, client 88 = gpusrd" (the GPU), address 0: GPU reads do reach the memory controller.
 * Here: log the error registers, clear them (write 1 to INTSTATUS, as Linux's handler does), then point the PRAMIN
 * window at different places, read 4 words and log the registers again after each. Writes: BAR0_WINDOW (put back) and
 * the MC_INTSTATUS clear. No GPU write to RAM. Register offsets: Linux drivers/memory/tegra (mc.c, mc.h). */
#define MC_BASE         0x70019000u
#define MC_INTSTATUS    (MC_BASE + 0x000u)
#define WINDOW_SYSMEM_COH (2u << 24)

static const struct { const char *name; uint32_t off; } mc_err_regs[] = {
    { "mc: INTSTATUS", 0x000 }, { "mc: ERR_STATUS", 0x008 }, { "mc: ERR_ADR", 0x00c },
    { "mc: ERR_SEC_STATUS", 0x67c }, { "mc: ERR_SEC_ADR", 0x680 },
    { "mc: ERR_GEN_CARVEOUT_STATUS", 0xc00 }, { "mc: ERR_GEN_CARVEOUT_ADR", 0xc04 },
    { "mc: ERR_VPR_STATUS", 0x654 }, { "mc: ERR_VPR_ADR", 0x658 },
    { "mc: ERR_ROUTE_STATUS", 0x9c0 }, { "mc: ERR_ROUTE_ADR", 0x9c4 },
};

static void mc_snapshot(const gp_io *io)
{
    uint32_t i;
    for (i = 0; i < sizeof(mc_err_regs) / sizeof(mc_err_regs[0]); i++) SAY(mc_err_regs[i].name, RD(MC_BASE + mc_err_regs[i].off));
}

static void mc_clear(const gp_io *io)
{
    uint32_t v = RD(MC_INTSTATUS);
    if (v) WR(MC_INTSTATUS, v);
    SAY("mc: INTSTATUS after clear", RD(MC_INTSTATUS));
}

static void mc_trial(const gp_io *io, const char *name, uint32_t window, volatile uint32_t *page)
{
    uint32_t i, got, match = 0;

    mc_clear(io);
    SAY(name, window);
    WR(BAR0_WINDOW, window);
    SAY("mc: BAR0_WINDOW read back", RD(BAR0_WINDOW));
    for (i = 0; i < 4; i++) {
        SAY("mc: reading", PRAMIN + i * 4);
        got = RD(PRAMIN + i * 4);
        SAY("mc: value", got);
        if (page && got == page[i]) match++;
    }
    if (page) SAY("mc: words matching RAM (of 4)", match);
    US(100);
    mc_snapshot(io);
    SAY("mc: GPU PBUS_INTR_0", RD(BAR0 + 0x001100u));
}

static int window_page(const volatile uint32_t *p, uint64_t addr) { return p && !(addr & 0xffffu) && !(addr >> 40); }

static void mc_test(const gp_io *io)
{
    uint32_t old = RD(BAR0_WINDOW);

    SAY("mc: INTMASK", RD(MC_BASE + 0x004u));
    SAY("mc: SMMU_CONFIG", RD(MC_BASE + 0x010u));
    SAY("mc: SMMU GPU ASID register", RD(MC_BASE + 0xaacu));
    SAY("mc: GPU PBUS_INTR_0", RD(BAR0 + 0x001100u));
    SAY("mc: BAR0_WINDOW before", old);
    SAY("mc: as found (latched since before this test)", 0);
    mc_snapshot(io);

    mc_trial(io, "mc: trial vidmem address 0", 0, 0);
    if (window_page(io->test_page, io->test_page_addr)) {
        SAY("mc: page address high", (uint32_t)(io->test_page_addr >> 32));
        SAY("mc: page address low", (uint32_t)io->test_page_addr);
        mc_trial(io, "mc: trial page, non-coherent", WINDOW_SYSMEM_NCOH | (uint32_t)(io->test_page_addr >> 16), io->test_page);
    }
    if (window_page(io->low_page, io->low_page_addr)) {
        SAY("mc: low page address", (uint32_t)io->low_page_addr);
        mc_trial(io, "mc: trial low page, non-coherent", WINDOW_SYSMEM_NCOH | (uint32_t)(io->low_page_addr >> 16), io->low_page);
        mc_trial(io, "mc: trial low page, coherent", WINDOW_SYSMEM_COH | (uint32_t)(io->low_page_addr >> 16), io->low_page);
    }
    WR(BAR0_WINDOW, old);
    SAY("mc: BAR0_WINDOW restored", RD(BAR0_WINDOW));
    mc_clear(io);
    SAY("mc: done", 0);
}

/* ---- pramin: CPU <-> GPU through the PRAMIN window, on several RAM pages -----------------------------------------
 * The GPU writes a page only after it has read all 16 words the CPU put there, so the window is known to be on our
 * own memory. Same steps as the 0.9.6c binary of 12/25, whose source was never in this repository. */
static uint32_t pramin_match(const gp_io *io, uint32_t window, uint32_t pattern)
{
    uint32_t i, match = 0;

    mc_clear(io);
    SAY("pramin: window", window);
    WR(BAR0_WINDOW, window);
    if (RD(BAR0_WINDOW) != window) { SAY("pramin: window did not stick, skipped", RD(BAR0_WINDOW)); return 0; }
    for (i = 0; i < 16; i++) {
        uint32_t got = RD(PRAMIN + i * 4);
        if (i == 0) SAY("pramin: GPU word 0", got);
        if (got == (pattern | i)) match++;
    }
    SAY("pramin: words matching (of 16)", match);
    SAY("pramin: MC INTSTATUS", RD(MC_INTSTATUS));
    return match;
}

static void pramin_pages(const gp_io *io)
{
    uint32_t old = RD(BAR0_WINDOW), n, i, match;

    SAY("pramin: pages", (uint32_t)io->npages);
    for (n = 0; n < (uint32_t)io->npages; n++) {
        volatile uint32_t *p = io->pages[n].p;
        uint64_t addr = io->pages[n].addr;
        uint32_t pattern = 0x5a000000u | (n << 16), window = WINDOW_SYSMEM_NCOH | (uint32_t)(addr >> 16);

        if (!io->sync || !window_page(p, addr)) { SAY("pramin: unusable page, skipped", n); continue; }
        SAY("pramin: page", n);
        SAY("pramin: address high", (uint32_t)(addr >> 32));
        SAY("pramin: address low", (uint32_t)addr);
        for (i = 0; i < 16; i++) { p[i] = pattern | i; p[0x400 + i] = 0; }
        io->sync(io->ctx, p);
        SAY("pramin: CPU word 0", p[0]);
        match = pramin_match(io, window, pattern);
        pramin_match(io, WINDOW_SYSMEM_COH | (uint32_t)(addr >> 16), pattern);
        if (match != 16) continue;
        SAY("pramin: writing through window", window);
        WR(BAR0_WINDOW, window);
        if (RD(BAR0_WINDOW) != window) { SAY("pramin: window did not stick, not writing", RD(BAR0_WINDOW)); continue; }
        for (i = 0; i < 16; i++) WR(PRAMIN + 0x1000 + i * 4, 0xc0de0000u | i);
        for (i = 0, match = 0; i < 16; i++) if (RD(PRAMIN + 0x1000 + i * 4) == (0xc0de0000u | i)) match++;
        SAY("pramin: GPU reads back (of 16)", match);
        io->sync(io->ctx, p);
        for (i = 0, match = 0; i < 16; i++) if (p[0x400 + i] == (0xc0de0000u | i)) match++;
        SAY("pramin: CPU sees GPU writes (of 16)", match);
    }
    WR(BAR0_WINDOW, old);
    SAY("pramin: BAR0_WINDOW restored", RD(BAR0_WINDOW));
    mc_clear(io);
    SAY("pramin: done", 0);
}

/* ---- nv: registers the Linux nouveau driver touches on GM20B / GK20A without going through any firmware -----------
 * Sources (addresses only): drivers/gpu/drm/nouveau/nvkm - subdev/{timer,bus,mc,privring,clk,fb,mmu,ltc,top},
 * engine/{fifo,ce,gr}. nouveau lists one copy engine for GM20B (mask 0x4 = CE2), matching this console's PTOP.
 * Single registers, read only, each logged BEFORE the read; zeros are logged too. */
typedef struct { uint32_t enable, off; } nv_reg;
static const nv_reg nv_regs[] = {
    /* MC */      {0,0x000000},{0,0x000100},{0,0x000140},{0,0x00017c},{0,0x000200},{0,0x000204},{0,0x000260},{0,0x000640},
    /* PBUS */    {0,0x001100},{0,0x001140},{0,0x001700},{0,0x001704},{0,0x001714},{0,0x009080},{0,0x009084},{0,0x009088},
    /* PTIMER */  {0,0x009100},{0,0x009140},{0,0x009200},{0,0x009210},{0,0x009420},
    /* fuse/top */{0,0x021944},{0,0x021948},{0,0x021c04},{0,0x021c14},{0,0x022400},{0,0x022430},{0,0x022434},{0,0x022438},
    /* clock */   {0,0x137000},{0,0x137004},{0,0x13700c},{0,0x137010},{0,0x137014},{0,0x137018},{0,0x13701c},{0,0x137100},
                  {0,0x137250},{0,0x132800},{0,0x132804},{0,0x13280c},{0,0x132810},{0,0x1328a0},{0,0x020160},
    /* FB / MMU */{0,0x100800},{0,0x100804},{0,0x100c80},{0,0x100cb8},{0,0x100cbc},{0,0x100cc4},{0,0x100cc8},{0,0x100ccc},
    /* LTC */     {0,0x12006c},{0,0x120070},{0,0x120074},{0,0x120078},{0,0x17e264},{0,0x17e26c},{0,0x17e270},{0,0x17e274},
                  {0,0x17e278},{0,0x17e27c},{0,0x17e280},{0,0x17e338},{0,0x17e33c},{0,0x17e340},{0,0x17e344},{0,0x17e348},
                  {0,0x17e34c},
    /* PFIFO */   {PMC_ENABLE_PFIFO,0x002100},{PMC_ENABLE_PFIFO,0x002140},{PMC_ENABLE_PFIFO,0x002254},
                  {PMC_ENABLE_PFIFO,0x002270},{PMC_ENABLE_PFIFO,0x002274},{PMC_ENABLE_PFIFO,0x002284},
                  {PMC_ENABLE_PFIFO,0x00256c},{PMC_ENABLE_PFIFO,0x002a00},{PMC_ENABLE_PFIFO,0x002a04},
                  {PMC_ENABLE_PFIFO,0x003080},{PMC_ENABLE_PFIFO,0x040108},{PMC_ENABLE_PFIFO,0x040120},
                  {PMC_ENABLE_PFIFO,0x040148},{PMC_ENABLE_PFIFO,0x04014c},{PMC_ENABLE_PFIFO,0x040150},
                  {PMC_ENABLE_PFIFO,0x040154},{PMC_ENABLE_PFIFO,0x800000},{PMC_ENABLE_PFIFO,0x800004},
    /* CE2 */     {PMC_ENABLE_CE2,0x106904},{PMC_ENABLE_CE2,0x106908},{PMC_ENABLE_CE2,0x106f14},
    /* PGRAPH */  {PMC_ENABLE_GR,0x400100},{PMC_ENABLE_GR,0x400108},{PMC_ENABLE_GR,0x40013c},{PMC_ENABLE_GR,0x400500},
                  {PMC_ENABLE_GR,0x409604},{PMC_ENABLE_GR,0x409800},{PMC_ENABLE_GR,0x409804},{PMC_ENABLE_GR,0x409808},
                  {PMC_ENABLE_GR,0x40980c},{PMC_ENABLE_GR,0x41833c},{PMC_ENABLE_GR,0x418880},{PMC_ENABLE_GR,0x418890},
                  {PMC_ENABLE_GR,0x418894},{PMC_ENABLE_GR,0x4188ac},{PMC_ENABLE_GR,0x4188b0},{PMC_ENABLE_GR,0x4188b4},
                  {PMC_ENABLE_GR,0x4188b8},{PMC_ENABLE_GR,0x419e44},{PMC_ENABLE_GR,0x419e4c},
};

static void nv_survey(const gp_io *io)
{
    uint32_t enable0 = RD(PMC_ENABLE), last = 0, i;

    for (i = 0; i < sizeof(nv_regs) / sizeof(nv_regs[0]); i++) {
        if (nv_regs[i].enable != last) {
            last = nv_regs[i].enable;
            WR(PMC_ENABLE, enable0 | last);
            US(100);
            SAY("nv: PMC_ENABLE", RD(PMC_ENABLE));
        }
        SAY("nv: reading", BAR0 + nv_regs[i].off);
        SAY("nv: value", RD(BAR0 + nv_regs[i].off));
    }
    WR(PMC_ENABLE, enable0);
    SAY("nv: PMC_ENABLE restored", RD(PMC_ENABLE));
}

/* ---- soc: the units around the GPU that rendering needs (display, Host1x, memory controller) ---------------------
 * Read only, and the GPU is not powered. Registers of a unit are read only if its power partition is on, its clock is
 * enabled and its reset is released; otherwise the state is logged and the unit is skipped (an unclocked Tegra unit
 * can hang the CPU). Add a unit with one line of soc_units[]. Partition numbers follow Linux tegra powergate (T210);
 * clock / reset bits follow Linux clk-tegra210. Neither table has been checked on this console before 0.9.1. */
#define PMC_PWRGATE_STATUS 0x7000e438u
#define CAR_BASE_ADDR   0x60006000u
#define NO_PARTITION    0xffu
typedef struct { const char *name; uint32_t base, len, partition, en_off, rst_off, bit; } soc_unit;
static const soc_unit soc_units[] = {
    { "soc: display controller A",    0x54200000u, 0x200, 18,           0x10, 0x04, 27 },   /* partition DIS, L bit 27 */
    { "soc: DSI",                     0x54300000u, 0x100, 18,           0x14, 0x08, 16 },   /* DIS, H bit 16 (DSIA) */
    /* 0.9.3: more display / video units. Partition numbers and CAR bits are from memory of Linux clk-tegra210 / powergate
     * (T210) and NOT checked on this console: DC-B L26, DSIB U18, VIC V18, SOR0 V22, SOR1 V23, NVDEC W2, NVJPG W3.
     * The reset numbers in Linux's tegra210.dtsi (26, 82, 178, 182, 183, 194, 195) agree with these bit positions.
     * They only decide whether a unit is read at all; a wrong bit can mark a gated unit as on, and every register
     * is logged before it is read, so the last "soc: reading" line names a hang. Put the least certain units last. */
    { "soc: display controller B",    0x54240000u, 0x100, 19,           0x10, 0x04, 26 },
    { "soc: DSI-B",                   0x54400000u, 0x100, 19,           0x18, 0x0c, 18 },
    { "soc: VIC",                     0x54340000u, 0x100, 23,           0x360, 0x358, 18 },
    { "soc: NVDEC",                   0x54480000u, 0x100, 25,           0x364, 0x35c, 2 },
    { "soc: NVJPG",                   0x54380000u, 0x100, 26,           0x364, 0x35c, 3 },
    /* 12/25 (0.9.3 on the console): SOR0 passed power / clock / reset (0x110) and the console froze on its FIRST register
     * (0x54540000). The gate check does not make a unit safe. State only until the cause is known; SOR1 never ran. */
    { "soc: SOR0 (state only)",       0x54540000u, 0,     17,           0x360, 0x358, 22 },
    { "soc: SOR1 (state only)",       0x54580000u, 0,     17,           0x360, 0x358, 23 },
    /* len 0 = log the state only. 12/20 (0.9.1): Host1x passed the power / clock / reset check, answered at +0x0 and +0x4,
     * then the console froze somewhere in +0x8..+0xff. Do not scan it from the base again; look for the register apertures. */
    { "soc: Host1x (state only)",     0x50000000u, 0,     NO_PARTITION, 0x10, 0x04, 28 },   /* CLK_OUT_ENB_L / RST_DEVICES_L bit 28 */
};
static const struct { const char *name; uint32_t enable, reset; } soc_car[] = {
    { "L", 0x10, 0x04 }, { "H", 0x14, 0x08 }, { "U", 0x18, 0x0c }, { "V", 0x360, 0x358 },
    { "W", 0x364, 0x35c }, { "X", 0x280, 0x28c }, { "Y", 0x298, 0x2a4 },
};

/* One register per log line BEFORE the read, so a hang names the exact address (scan_block skips zeros and logs only
 * per 256 bytes; the 12/20 Host1x freeze could not be located that way). Slower, so only for soc units. */
static void scan_careful(const gp_io *io, uint32_t base, uint32_t len)
{
    uint32_t off, v;
    for (off = 0; off < len; off += 4) {
        SAY("soc: reading", base + off);
        v = RD(base + off);
        if (v) SAY("soc: value", v);
    }
}

/* Host1x, 0.9.3: single registers only, never a range. Linux (drivers/gpu/host1x, host1x05 = Tegra210) puts the sync
 * registers at base + sync_offset 0x2100 and channel N at base + N * 0x4000; the 12/20 freeze was inside channel 0
 * (+0x8..+0xff). Offsets below: CMDPROC_STOP 0xac, USEC_CLK 0x1a4, CTXSW_TIMEOUT_CFG 0x1a8, IP_BUSY_TIMEOUT 0x1bc,
 * SYNCPT_BASE(0) 0x600, SYNCPT(0..3) 0xf80..0xf8c, all + 0x2100. Only facts (addresses) were taken from Linux. */
static const uint32_t host1x_probe[] = {
    0x500021acu, 0x500022a4u, 0x500022a8u, 0x500022bcu, 0x50002700u,
    0x50003080u, 0x50003084u, 0x50003088u, 0x5000308cu,
};

static void soc_survey(const gp_io *io)
{
    uint32_t pg = RD(PMC_PWRGATE_STATUS), i, on, clk, rst;

    SAY("soc: PMC PWRGATE_STATUS (bit n = partition n on)", pg);
    SAY("soc: partition 18 DIS (display)", (pg >> 18) & 1u);
    SAY("soc: partition 19 DISB", (pg >> 19) & 1u);
    SAY("soc: partition 17 SOR", (pg >> 17) & 1u);
    SAY("soc: partition 23 VIC", (pg >> 23) & 1u);
    SAY("soc: partition 25 NVDEC", (pg >> 25) & 1u);
    SAY("soc: partition 26 NVJPG", (pg >> 26) & 1u);
    SAY("soc: partition 2 VENC", (pg >> 2) & 1u);
    SAY("soc: partition 1 3D (GPU)", (pg >> 1) & 1u);
    for (i = 0; i < sizeof(soc_car) / sizeof(soc_car[0]); i++) {
        SAY(soc_car[i].name, 0);                                     /* which CAR bank the next two lines are */
        SAY("soc: CAR clock enable", RD(CAR_BASE_ADDR + soc_car[i].enable));
        SAY("soc: CAR reset (1 = held)", RD(CAR_BASE_ADDR + soc_car[i].reset));
    }
    scan_block(io, "soc: memory controller", 0x70019000u, 0x200);
    for (i = 0; i < sizeof(soc_units) / sizeof(soc_units[0]); i++) {
        const soc_unit *u = &soc_units[i];
        on = u->partition == NO_PARTITION ? 1u : (pg >> u->partition) & 1u;
        clk = (RD(CAR_BASE_ADDR + u->en_off) >> u->bit) & 1u;
        rst = (RD(CAR_BASE_ADDR + u->rst_off) >> u->bit) & 1u;
        SAY(u->name, u->base);
        SAY("soc: unit power / clock / reset", (on << 8) | (clk << 4) | rst);
        if (on && clk && !rst && !u->len) SAY("soc: state only, not read", u->base);
        else if (on && clk && !rst) scan_careful(io, u->base, u->len);
        else SAY("soc: skipped (not powered, not clocked or in reset)", u->base);
    }
    clk = (RD(CAR_BASE_ADDR + 0x10) >> 28) & 1u;
    rst = (RD(CAR_BASE_ADDR + 0x04) >> 28) & 1u;
    SAY("soc: Host1x sync registers (single reads)", 0x50002100u);
    if (clk && !rst) {
        for (i = 0; i < sizeof(host1x_probe) / sizeof(host1x_probe[0]); i++) {
            SAY("soc: reading", host1x_probe[i]);
            SAY("soc: value", RD(host1x_probe[i]));
        }
    } else SAY("soc: skipped (not clocked or in reset)", 0x50002100u);
    SAY("soc: done", 0);
}

gp_result gp_run(const gp_io *io, int mode, uint32_t *boot0)
{
    uint8_t id, vout, dvs, ctrl1, ctrl2, gpio, ame;
    uint32_t clk0, pllp0, v;
    gp_result r = GP_WRITE_FAILED;
    int bad = 0, stage = 0;

    *boot0 = 0;
    if (mode == GP_REPEAT) {   /* every cycle does all of GP_GO's checks, so it also proves the last restore */
        for (v = 1; v <= GP_REPEAT_CYCLES; v++) {
            SAY("repeat: cycle", v);
            r = gp_run(io, GP_GO, boot0);
            if (r != GP_OK) {
                SAY("repeat: stopped at cycle", v);
                return r;
            }
            US(100000);
        }
        SAY("repeat: cycles completed", GP_REPEAT_CYCLES);
        return GP_OK;
    }
    if (mode == GP_DMA) {          /* a hung route must not spoil the next one: full power cycle in between */
        gp_result r = gp_run(io, GP_DMA_VIRT, boot0);
        if (r != GP_OK) return r;
        US(100000);
        return gp_run(io, GP_DMA_PHYS, boot0);
    }
    v = RD(HIDREV);
    SAY("HIDREV", v);
    if ((v & 0xfff0u) != 0x2110u) return GP_WRONG_SOC;
    if (mode == GP_SOC) { soc_survey(io); return GP_OK; }   /* reads only, the GPU stays off */
    if (!(RD(RST_X) & GPU_RST) || !(RD(GPU_RG_CNTRL) & 1u)) return GP_NOT_IDLE;
    if (!(RD(CLK_ENB_H) & (1u << 15))) return GP_CLOCK_OFF;
    if (io->i2c_read(io->ctx, RAIL, RAIL_ID1, &id) || io->i2c_read(io->ctx, RAIL, RAIL_VOUT, &vout) ||
        io->i2c_read(io->ctx, RAIL, RAIL_DVS, &dvs) || io->i2c_read(io->ctx, RAIL, RAIL_CTRL1, &ctrl1) ||
        io->i2c_read(io->ctx, RAIL, RAIL_CTRL2, &ctrl2) ||
        io->i2c_read(io->ctx, PMIC, PMIC_GPIO6, &gpio) || io->i2c_read(io->ctx, PMIC, PMIC_AME, &ame))
        return GP_PMIC_MISMATCH;
    SAY("rail ID1", id);
    SAY("rail VOUT", vout);
    SAY("rail VOUT_DVS", dvs);
    SAY("rail CONTROL1", ctrl1);
    SAY("rail CONTROL2", ctrl2);
    SAY("GPIO6", gpio);
    SAY("AME_GPIO", ame);
    /* Only continue if the rail is off, VOUT is 0.95..1.00 V, and its enable pin is a plain GPIO not driving high.
     * The second voltage slot (DVS) is not checked: it is set to the VOUT value before power-on, as the existing
     * driver and hekate do (seen on one console: 1.0 V in one session, 1.1 V in another), and restored after. */
    if (id != 0x12 || (vout & 0x80) || !rail_code_ok(vout) ||
        (ame & (1u << 6)) || (!(gpio & 0x02) && (gpio & 0x08)))
        return GP_PMIC_MISMATCH;
    if (mode == GP_DRY) return GP_CHECKS_PASSED;

    clk0 = RD(CLK_ENB_X);
    pllp0 = RD(PLLP_OUT5);
    SAY("saved CLK_ENB_X", clk0);
    SAY("saved PLLP_OUT5", pllp0);

    SAY("step 1: rail CONTROL1/2", ((uint32_t)RAIL_CTRL1_RUN << 8) | RAIL_CTRL2_RUN);
    stage = 1;
    if (i2c_set(io, RAIL, RAIL_CTRL1, RAIL_CTRL1_RUN) || i2c_set(io, RAIL, RAIL_CTRL2, RAIL_CTRL2_RUN)) goto undo;
    SAY("step 2: both voltage slots, enable bit", vout | 0x80u);
    stage = 2;
    if (i2c_set(io, RAIL, RAIL_DVS, (uint8_t)(vout | 0x80)) || i2c_set(io, RAIL, RAIL_VOUT, (uint8_t)(vout | 0x80)))
        goto undo;
    SAY("step 3: GPIO6 high", GPIO_OUT_HIGH);
    stage = 3;
    if (i2c_set(io, PMIC, PMIC_GPIO6, GPIO_OUT_HIGH)) goto undo;
    US(5000);
    v = (pllp0 & ~PLLP_OUT5_MASK) | PLLP_OUT5_204M;
    SAY("step 4: PLLP_OUT5 204 MHz", v);
    stage = 4;
    WR(PLLP_OUT5, v);
    if (check(io, PLLP_OUT5, PLLP_OUT5_MASK, PLLP_OUT5_204M)) goto undo;
    SAY("step 5: GPU clocks on", GPU_BITS);
    stage = 5;
    WR(CLK_ENB_X_SET, GPU_BITS);
    if (check(io, CLK_ENB_X, GPU_BITS, GPU_BITS)) goto undo;
    US(10);
    SAY("step 6: hold reset, remove clamp", 0);
    stage = 6;
    WR(RST_X_SET, GPU_RST);
    US(10);
    WR(GPU_RG_CNTRL, 0);
    if (check(io, GPU_RG_CNTRL, 1, 0)) goto undo;
    US(10);
    SAY("step 7: release reset with the gate clock stopped", GPU_RST);
    stage = 7;
    WR(CLK_ENB_X_CLR, GPU_RST);      /* same bit number in the clock and reset registers */
    US(2);
    WR(RST_X_CLR, GPU_RST);
    US(2);
    WR(CLK_ENB_X_SET, GPU_RST);
    if (check(io, RST_X, GPU_RST, 0) || check(io, CLK_ENB_X, GPU_BITS, GPU_BITS)) goto undo;
    US(100);
    SAY("step 8: read BOOT_0 (a hang here means the GPU did not answer)", GPU_BOOT_0);
    *boot0 = RD(GPU_BOOT_0);
    SAY("BOOT_0", *boot0);
    r = (*boot0 == 0 || *boot0 == 0xffffffffu) ? GP_NO_ANSWER : GP_OK;
    if (r == GP_OK && mode >= GP_INFO) {
        if ((*boot0 >> 20) != 0x12bu) SAY("not a GM20B id, skipping the rest", *boot0);
        else {
            inventory(io);
            if ((mode == GP_FALCON || mode == GP_DUMP) && falcon_ping(io, PMU, PMC_ENABLE_PMU)) r = GP_FALCON_NO_RUN;
            if (mode == GP_RING || mode == GP_MMIO || mode == GP_SURVEY || mode == GP_MC || mode == GP_NV || mode == GP_PRAMIN || mode == GP_DMA_VIRT || mode == GP_DMA_PHYS) gp_privring_init(io);
            if (mode == GP_DMA_VIRT || mode == GP_DMA_PHYS) gp_dma_test(io, mode == GP_DMA_VIRT);
            if (mode == GP_PRAMIN) pramin_pages(io);
            if (mode == GP_MC) mc_test(io);
            if (mode == GP_PMU) gp_pmu_state(io);
            if (mode == GP_NV) nv_survey(io);
            if (mode == GP_SURVEY) survey(io);
            if (mode == GP_MMIO) {
                if (falcon_mmio(io, FECS, fecs_ops, sizeof(fecs_ops) / sizeof(fecs_ops[0]))) r = GP_FALCON_NO_RUN;
                if (falcon_mmio(io, GPCCS, gpccs_ops, sizeof(gpccs_ops) / sizeof(gpccs_ops[0]))) r = GP_FALCON_NO_RUN;
            }
            if (mode == GP_FECS || mode == GP_RING) {     /* try both, whatever the first one does */
                int fecs = falcon_ping(io, FECS, PMC_ENABLE_GR), gpccs = falcon_ping(io, GPCCS, PMC_ENABLE_GR);
                /* fecs mode: GPCCS answers 0xBADF3000 until the ring is up (seen on the console). The first try stays
                 * in the log; then bring the ring up and try again, so this mode does not depend on 'ring'. */
                if (mode == GP_FECS && (fecs || gpccs)) {
                    SAY("fecs: retry after ring init", 0);
                    gp_privring_init(io);
                    fecs = falcon_ping(io, FECS, PMC_ENABLE_GR);
                    gpccs = falcon_ping(io, GPCCS, PMC_ENABLE_GR);
                }
                if (fecs || gpccs) r = GP_FALCON_NO_RUN;
            }
            if (mode == GP_DUMP) dump(io);
        }
    }

undo:
    /* Clamp first, then reset, clocks, and the rail. Keep going after a failure: everything must be tried. */
    SAY("restore from stage", (uint32_t)stage);
    if (stage >= 6) {
        WR(GPU_RG_CNTRL, 1); bad |= check(io, GPU_RG_CNTRL, 1, 1); US(10);
        WR(RST_X_SET, GPU_RST); bad |= check(io, RST_X, GPU_RST, GPU_RST); US(10);
    }
    if (stage >= 5) {
        if (GPU_BITS & ~clk0) WR(CLK_ENB_X_CLR, GPU_BITS & ~clk0);
        if (GPU_BITS & clk0) WR(CLK_ENB_X_SET, GPU_BITS & clk0);
        bad |= check(io, CLK_ENB_X, GPU_BITS, clk0 & GPU_BITS);
    }
    if (stage >= 4) {
        WR(PLLP_OUT5, (RD(PLLP_OUT5) & ~PLLP_OUT5_MASK) | (pllp0 & PLLP_OUT5_MASK));
        bad |= check(io, PLLP_OUT5, PLLP_OUT5_MASK, pllp0 & PLLP_OUT5_MASK);
    }
    if (stage >= 3) bad |= i2c_set(io, PMIC, PMIC_GPIO6, gpio);    /* rail off before touching its settings */
    if (stage >= 2) {
        bad |= i2c_set(io, RAIL, RAIL_VOUT, vout);
        bad |= i2c_set(io, RAIL, RAIL_DVS, dvs);
    }
    if (stage >= 1) {
        bad |= i2c_set(io, RAIL, RAIL_CTRL1, ctrl1);
        bad |= i2c_set(io, RAIL, RAIL_CTRL2, ctrl2);
    }
    return bad ? GP_RESTORE_FAILED : r;
}

const char *gp_result_name(gp_result r)
{
    static const char *const n[] = { "OK", "CHECKS_PASSED (dry run)", "WRONG_SOC", "GPU_NOT_IDLE", "I2C5_CLOCK_OFF",
                                     "PMIC_MISMATCH", "WRITE_FAILED", "NO_ANSWER", "RESTORE_FAILED (power off now)",
                                     "FALCON_DID_NOT_RUN" };
    return (unsigned)r < sizeof(n) / sizeof(n[0]) ? n[r] : "?";
}
