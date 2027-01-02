/* SPDX-License-Identifier: GPL-2.0-only
 * Host test with a register model seeded from the console's GpuProbe 1.1 log (2026-12-12).
 * This checks ordering, refusal and rollback. It does NOT prove the real hardware behaves like the model. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "gpuping.h"

typedef struct {
    uint32_t hidrev, clk_h, clk_x, rst_x, pllp, clamp, boot0;
    uint8_t vout, gpio, id, ame;
    int writes, fail_at, forbidden;   /* fail_at: the Nth write is silently dropped */
    uint8_t dvs, ctrl1, ctrl2;
    int gated_release;   /* reset was released while the gate clock was stopped */
    uint32_t pmc_en, imem[64], dmem[256];
    uint32_t s409800, s41a800, s502800;   /* GPU scratch registers */
    int ring;           /* set once the enumerate command was written */
    int gr_started, iport, dport, stopped, started, falcon_ver, secure_block;   /* secure_block: refuses to run our code */
    uint32_t timer;     /* PTIMER model: advances on every read */
    uint32_t pg, en_l, rst_l, rst_h;   /* soc: power gates, CAR L enable, reset L / H */
    int lenient;        /* survey: unknown register blocks read as 0 */
    uint32_t en_v, rst_v;   /* soc: CAR V bank clock enable / reset (SOR0 / SOR1, VIC) */
    uint32_t window;    /* PBUS BAR0_WINDOW */
    int pramin_hits;    /* PRAMIN words served from the test page */
    uint32_t mc_int; int mc_clears;   /* MC_INTSTATUS, write 1 to clear */
    int bind, bound, xfers, no_bind, blind; uint32_t itfen, trf_base, trf_moff;   /* dma */
    int ctx_free, phys_ok, stuck;          /* DMACTL require-ctx cleared, FBIF CTL bit 7, last transfer never went idle */
    uint32_t elpg;                         /* PMC_ELPG_ENABLE */
    uint32_t mmu_ctrl, inv_pdb; int invalidated, virt_xfers;
    uint32_t ltc, dbg[3]; int pmu_ungated;   /* dma: memory setup before the Falcon starts */
} model;

static volatile uint32_t test_page[0x410], low_page[4], pram_page[0x1800], pram_blind[0x410];
/* Simulator knobs. What GM20B really needs for Falcon DMA is unknown, so each hypothesis is one setting. */
#define NEED_ELPG  1u     /* ELPG_ENABLE XBAR/PFB/HUB (the 0.9.14 guess) */
#define NEED_UNITS 2u     /* PMC_ENABLE XBAR/L2/PFB/HUB */
#define NEED_RING  4u     /* priv ring enumerated after the units came on */
#define NEED_NEVER 8u     /* something we have not thought of */
#define NEED_VIRT 16u     /* only DMA through the page tables completes */
static struct { uint32_t need, asid, flush, hot, no_stick; int ring_ok, blocked_at_reset, hung; } sim = { NEED_ELPG | NEED_UNITS | NEED_RING, 0, 0, 0, 0, 0, 0, 0 };
static void sim_reset(uint32_t need) { memset(&sim, 0, sizeof(sim)); sim.need = need; }
static const gp_page pram[] = { { pram_page, 0x92000000u }, { pram_blind, 0x93000000u } };
static void sync_page(void *c, volatile uint32_t *p) { (void)c; (void)p; }
static uint64_t arm_ticks;
static void ps(void *c) { (void)c; }
static uint64_t tk(void *c) { (void)c; return arm_ticks += 19200000u; }

static const model initial = { 0x00022117, 1u << 15, 0x23020780, 0x01E42049, 0x00030000, 1, 0x12B000A1,
                               0x3f, 0x02, 0x12, 0x1c, 0, 0, 0, 0xcf, 0x02, 0x9d, 0, 0x00000120, {0}, {0}, 0, 0, 0, 0, 0, 0, 0, 1, 0, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, {0}, 0 };   /* en_v, rst_v after pramin_hits;  scratch x3, ring, gr_started, iport, dport, stopped=1, started, falcon_ver=5, secure_block, timer, pg, en_l, rst_l, rst_h, lenient, window, pramin_hits */
static int dropped(model *m) { return ++m->writes == m->fail_at; }
static int powered(const model *m) { return (m->vout & 0x80) && (m->gpio & 0x0b) == 0x09; }

static uint32_t *scratch(model *m, uint32_t a)
{
    return a == 0x409800 ? &m->s409800 : a == 0x41a800 ? &m->s41a800 : a == 0x502800 ? &m->s502800 : 0;
}
static uint32_t rd(void *c, uint32_t a)
{
    model *m = c;
    switch (a) {
    case 0x70000804: return m->hidrev;
    case 0x60006014: return m->clk_h;
    case 0x60006280: return m->clk_x;
    case 0x6000628c: return m->rst_x;
    case 0x6000667c: return m->pllp;
    case 0x7000e6d4: return m->clamp;
    case 0x70019970: return sim.hot;
    case 0x70019974: return sim.hot & 4u;
    case 0x70019aac: return sim.asid;
    case 0x7000e438: return m->pg;
    case 0x60006004: return m->rst_l;
    case 0x60006008: return m->rst_h;
    case 0x60006010: return m->en_l;
    case 0x60006360: return m->en_v;
    case 0x60006358: return m->rst_v;
    case 0x6000600c: case 0x60006018: case 0x6000635c: case 0x60006364:
    case 0x60006298: case 0x600062a4: return 0;
    case 0x57000000:   /* touching the GPU unpowered / clamped / in reset would hang a real console */
        if (!powered(m) || m->clamp || (m->rst_x & (1u << 24)) || !(m->clk_x & (1u << 24))) m->forbidden++;
        return m->boot0;
    }
    if (a == 0x70019000) return m->mc_int;
    if (a >= 0x70019000 && a < 0x70020000) return 0;                                     /* memory controller: always on */
    if (a >= 0x50000000 && a < 0x50034000) {                                             /* Host1x: L28 */
        if (!((m->en_l >> 28) & 1) || ((m->rst_l >> 28) & 1)) m->forbidden++;
        return 0;
    }
    if (a >= 0x54200000 && a < 0x54200200) {                                             /* display A: DIS + L27 */
        if (!((m->pg >> 18) & 1) || !((m->en_l >> 27) & 1) || ((m->rst_l >> 27) & 1)) m->forbidden++;
        return 0;
    }
    if (a >= 0x54300000 && a < 0x54300100) {                                             /* DSI: DIS + H16 */
        if (!((m->pg >> 18) & 1) || !((m->clk_h >> 16) & 1) || ((m->rst_h >> 16) & 1)) m->forbidden++;
        return 0;
    }
    if (a >= 0x54240000 && a < 0x54600000) {                                             /* DC-B, VIC, NVDEC, ...: model keeps them gated */
        m->forbidden++;
        return 0;
    }
    if (a >= 0x57000000 && a < 0x58000000) {
        if (!powered(m) || (m->rst_x & (1u << 24))) m->forbidden++;
        a -= 0x57000000;
        if (a == 0x200) return m->pmc_en;
        if (a == 0x20c) return m->elpg;
        if (a == 0x100c10) return (m->pmc_en & (1u << 20)) ? sim.flush : 0xbadf1100u;
        if (a == 0x70000) return 0;
        if (a == 0x1700) return m->window;
        if (a >= 0x700000 && a < 0x701040 && !m->blind && (m->window == 0x03009200u || m->window == 0x02009200u)) return pram_page[(a - 0x700000) / 4];
        if (a >= 0x700000 && a < 0x701040 && m->window == 0x03009000u) { m->pramin_hits++; return test_page[(a - 0x700000) / 4]; }
        if (a >= 0x700000 && a < 0x700010 && (m->window == 0x03009100u || m->window == 0x02009100u)) return low_page[(a - 0x700000) / 4];
        if (a >= 0x700000 && a < 0x700010) { m->mc_int |= 0x40; return 0xffffffffu; }   /* decode error */
        if (a == 0x100c80) return 0x00208001u | m->mmu_ctrl | (m->invalidated ? 0x8000u : 0u);
        if (a == 0x259c) return 0;
        if (a == 0x22454) return 2;
        if (a == 0x12006c) return 1;
        if (a == 0x140518) return 5;
        if (a == 0x17e20c) return 0;
        if (a == 0x17e27c) return m->ltc;
        if (a >= 0x100cc4 && a <= 0x100ccc) return m->dbg[(a - 0x100cc4) / 4];
        if (a == 0x21434) return 1;
        if ((a >= 0x100c00 && a < 0x100d00) || (a >= 0x1100 && a < 0x1200)) return 0;
        if (a >= 0x106000 && a < 0x106400 && !(m->pmc_en & (1u << 21))) return 0xbadf1100u;
        if (a == 0x137250 || a == 0x122204 || a == 0x120058) return 0;
        if (scratch(m, a)) return *scratch(m, a);
        if (a == 0x400700 || a == 0x502608) return 0;
        if (a >= 0x9400 && a < 0x9420) return a == 0x9410 ? 0 : (m->timer += 1000);   /* PTIMER */
        if ((a >= 0x400000 && a < 0x401000) || (a >= 0x500000 && a < 0x501000)) {      /* needs the graphics enable */
            if (!(m->pmc_en & (1u << 12))) { m->forbidden++; return 0xbadf1100u; }
            return a == 0x400100 ? 0 : 0;
        }
        if ((a >= 0x1000 && a < 0x1400) || (a >= 0x2000 && a < 0x2400) || (a >= 0x40000 && a < 0x40200) ||
            (a >= 0x100000 && a < 0x100400) || a == 0x100c80 || (a >= 0x17e000 && a < 0x17e100) || (a >= 0x120000 && a < 0x120100) ||
            (a >= 0x122000 && a < 0x122100)) return a == 0x2200 ? 0xbad00200u : 0;
        if (a >= 0x41a000 && a < 0x41b000 && !m->ring) return 0xbadf3000u;
        if (a >= 0x22700 && a < 0x22800) return a == 0x22700 ? 0x80000001u : 0;
        if ((a >= 0x409000 && a < 0x40a000) || (a >= 0x41a000 && a < 0x41b000)) {
            if (!(m->pmc_en & (1u << 12))) return 0xbadf1100u;
            a = 0x10a000 + (a & 0xfff);
        } else if (a >= 0x10a000 && !(m->pmc_en & (1u << 13))) return 0xbadf1000u;
        if (a >= 0x10a000 && a < 0x10b000) {
            switch (a - 0x10a000) {
            case 0x048: return m->itfen;
            case 0x004: case 0x058: case 0x090: case 0x0dc: return 0;
            case 0x118: return m->stuck ? 0x4600u : 2u;
            case 0xe24: return 0x110u | (m->phys_ok ? 0x80u : 0u);
            case 0x20c: return (uint32_t)m->bind << 12;
            case 0x480: case 0xe10: return 6;
            case 0x100: return m->stopped ? 0x10 : 0;
            case 0x108: return 0x00000180;
            case 0x10c: return m->ctx_free ? 0u : 1u;
            case 0x12c: return (uint32_t)m->falcon_ver;
            case 0x240: return 0;
            case 0x1c4: return m->dmem[m->dport++ & 255];
            }
            return 0;
        }
        if (a < 0x400) return 0;
        if (m->lenient) return 0;
    }
    assert(!"unexpected read");
    return 0;
}
static void wr(void *c, uint32_t a, uint32_t v)
{
    if (a == 0x70019000) { model *mm = c; mm->writes++; mm->mc_int &= ~v; mm->mc_clears++; return; }
    model *m = c;
    if (a == 0x70019970) { sim.hot = v; return; }
    if (a == 0x57100c10) { sim.flush = v; return; }
    if (a == 0x57070000) return;
    if (a == 0x57100c80) { m->mmu_ctrl = v & 0x800u; return; }
    if (a == 0x57100cb8) { m->inv_pdb = v; return; }
    if (a == 0x57100cbc) { assert(v == 0x80000001u); m->invalidated = 1; return; }
    if (a == 0x5700259c || a == 0x57002100) return;
    if (a == 0x7000e6d4 && !(v & 1) && !powered(m)) m->forbidden++;   /* unclamp with the rail off */
    if (dropped(m)) return;
    if (a >= 0x57100cc4 && a <= 0x57100ccc) { m->dbg[(a - 0x57100cc4) / 4] = v; return; }
    switch (a) {
    case 0x5717e27c: m->ltc = v; return;
    case 0x57100d14: case 0x57100c9c: case 0x57100d10: case 0x57100d30: case 0x57100d3c: case 0x57100d48:
    case 0x57100c98: case 0x5717e050: case 0x5717e35c: case 0x5717e030: case 0x5717e040: case 0x5717e3e0:
    case 0x5717e3c8: case 0x5717e000: case 0x5717e318: case 0x5717e20c: case 0x57100800:
    case 0x5710a17c: case 0x5710aa74: case 0x5710ae74: return;
    case 0x5710aa70: m->pmu_ungated = 1; return;
    }
    if ((a >= 0x57409000 && a < 0x5740a000) || (a >= 0x5741a000 && a < 0x5741b000)) {
        assert(m->pmc_en & (1u << 12));
        if ((a & 0xfff) == 0x100) m->gr_started++;
        a = 0x5710a000 + (a & 0xfff);
    }
    if (a >= 0x57701000 && a < 0x57701040) {          /* PRAMIN writes only with the window on our page */
        assert(m->window == 0x03009000u || m->window == 0x03009200u);   /* never the page the GPU cannot see */
        (m->window == 0x03009200u ? pram_page : test_page)[(a - 0x57700000) / 4] = v;
        return;
    }
    switch (a) {
    case 0x57137250: case 0x57122354: case 0x57128328: case 0x57124320: return;
    case 0x5712004c: assert(v == 0x4); return;
    case 0x57122204: assert(v == 0x2); m->ring = 1; sim.ring_ok = (m->pmc_en & 0x2010000cu) == 0x2010000cu; return;
    }
    switch (a) {
    case 0x60006284: m->clk_x |= v; break;
    case 0x60006288: m->clk_x &= ~v; break;
    case 0x60006290: m->rst_x |= v; break;
    case 0x60006294: if (!(m->clk_x & v)) m->gated_release = 1; m->rst_x &= ~v; break;
    case 0x6000667c: m->pllp = v; break;
    case 0x7000e6d4: m->clamp = v; break;
    case 0x57000200: v &= ~sim.no_stick; if (!(v & (1u << 13))) { if (sim.hung && (sim.hot & 4u)) sim.blocked_at_reset = 1; m->bind = 0; m->bound = 0; m->itfen = 0; m->ctx_free = 0; m->phys_ok = 0; m->stuck = 0; m->invalidated = 0; m->pmu_ungated = 0; } m->pmc_en = v; break;
    case 0x5710a048: m->itfen = v; break;
    case 0x5700020c: m->elpg = v; break;
    case 0x5710a004: case 0x5710a090: case 0x5710a200: case 0x5710ae00: case 0x5710ae04: case 0x5710ae08:
    case 0x5710ae0c: case 0x5710ae10: case 0x5710a11c: break;
    case 0x5710a480:                                    /* instance block: valid, non-coherent, our first page */
        assert(v == ((1u << 30) | (3u << 28) | (0x92000000u >> 12)) && (m->itfen & 1u));
        assert((pram_page[0x200 / 4] == (0x92001000u | 3u) || pram_page[0x200 / 4] == (0x92001000u | 4u)) && pram_page[0x208 / 4] == 0xffffffffu && pram_page[0x20c / 4] == 0xffu);
        if (!m->no_bind) m->bind = 5;
        break;
    case 0x5710a058: assert(m->bind == 5); m->bind = 0; m->bound = 1; break;
    case 0x5710a110: m->trf_base = v; break;
    case 0x5710a114: m->trf_moff = v; break;
    case 0x5710a118: {
        uint32_t off = (m->trf_base << 8) - 0x92000000u, k;
        int virt = (v >> 12) == 1u;
        assert(m->bound && (v & 0x700u) == 0x600u && (virt || (v >> 12) == 4u));
        if (virt) {                  /* walk the tables the way the GPU would: PDB, PDE 0, small PTE */
            uint32_t va = m->trf_base << 8, pte;
            assert(!m->phys_ok && m->mmu_ctrl && m->invalidated && m->inv_pdb == ((0x92001000u >> 12) << 4));
            assert(pram_page[0x200 / 4] == (0x92001000u | 4u) && (va >> 27) == 0);
            assert(pram_page[0x1000 / 4] == 0 && pram_page[0x1004 / 4] == (((0x92005000u >> 12) << 4) | 5u));
            pte = pram_page[0x5000 / 4 + (va >> 12) * 2];
            assert((pte & 1u) && pram_page[0x5000 / 4 + (va >> 12) * 2 + 1] == 0);
            off = ((pte >> 4) << 12) + (va & 0xfffu) - 0x92000000u;
        } else assert(m->phys_ok);
        assert(off + 256 <= sizeof(pram_page));
        assert(m->ltc == 1 && m->pmu_ungated && m->dbg[1] == (0x92006000u >> 8) && m->dbg[2] == (0x92007000u >> 8));
        if (!m->ctx_free || (sim.need & NEED_NEVER) || ((sim.need & NEED_VIRT) && !virt) ||
            ((sim.need & NEED_ELPG) && (m->elpg & 0x20100004u) != 0x20100004u) ||
            ((sim.need & NEED_UNITS) && (m->pmc_en & 0x2010000cu) != 0x2010000cu) ||
            ((sim.need & NEED_RING) && !sim.ring_ok)) { m->stuck = 1; sim.hung = 1; break; }
        for (k = 0; k < 64; k++) {
            if (v & 0x20u) pram_page[off / 4 + k] = m->dmem[m->trf_moff / 4 + k];
            else m->dmem[m->trf_moff / 4 + k] = pram_page[off / 4 + k];
        }
        m->xfers++;
        m->virt_xfers += virt;
        break;
    }
    case 0x57001700: m->window = v; break;
    case 0x5710a180: assert(v == (1u << 24)); m->iport = 0; break;
    case 0x5710a184: assert(m->iport < 64); m->imem[m->iport++] = v; break;
    case 0x5710a188: assert(v == 0); break;
    case 0x5710a1c0: m->dport = (int)((v & 0xffffu) / 4); break;
    case 0x5710a1c4: m->dmem[m->dport++ & 255] = v; break;
    case 0x5710a10c: m->ctx_free = !(v & 1u); break;
    case 0x5710ae24: m->phys_ok = (v >> 7) & 1u; break;
    case 0x5710a104: break;
    case 0x5710a100:
        assert(v == 2 && m->iport == 64);
        m->started = 1;
        if (m->imem[0] == 0x00490000u) {   /* falcon_mmio: walk the list the way the program does */
            uint32_t k;
            if (m->secure_block) break;
            m->dmem[2] = 0x00000180;
            for (k = 0; k < m->dmem[0]; k++) {
                uint32_t *e = &m->dmem[4 + 4 * k], reg = e[0] & ~0x40000000u;
                if (e[0] & 0x40000000u) { assert(scratch(m, reg)); *scratch(m, reg) = e[1]; }
                else e[2] = scratch(m, reg) ? *scratch(m, reg) : 0;
                m->dmem[1]++;
            }
            break;
        }
        assert(m->imem[0] == 0x12980001u && m->imem[4] == 0x02f80112u);
        /* stand-in for the CPU: this is NOT an emulation of the Falcon */
        if (!m->secure_block) m->dmem[1] = m->dmem[0] + 0x57344321u;
        break;
    default: assert(!"unexpected write");
    }
}
static int ird(void *c, uint8_t d, uint8_t r, uint8_t *v)
{
    model *m = c;
    if (d == 0x1c && r == 0) *v = m->vout;
    else if (d == 0x1c && r == 1) *v = m->dvs;
    else if (d == 0x1c && r == 2) *v = m->ctrl1;
    else if (d == 0x1c && r == 3) *v = m->ctrl2;
    else if (d == 0x1c && r == 4) *v = m->id;
    else if (d == 0x3c && r == 0x3c) *v = m->gpio;
    else if (d == 0x3c && r == 0x40) *v = m->ame;
    else assert(!"unexpected i2c read");
    return 0;
}
static int iwr(void *c, uint8_t d, uint8_t r, uint8_t v)
{
    model *m = c;
    if (dropped(m)) return 0;
    if (d == 0x1c && r == 0) { assert((v & 0x7f) == 0x3f); m->vout = v; }   /* voltage code never changes */
    else if (d == 0x1c && r == 1) m->dvs = v;
    else if (d == 0x1c && r == 2) m->ctrl1 = v;
    else if (d == 0x1c && r == 3) m->ctrl2 = v;
    else if (d == 0x3c && r == 0x3c) {
        /* the enable pin may only go high once the regulator is configured */
        if ((v & 0x08) && !(v & 0x02) && (m->ctrl1 != 0xb0 || m->ctrl2 != 0xc1 || (m->dvs & 0x7f) != 0x3f)) m->forbidden++;
        m->gpio = v;
    }
    else assert(!"unexpected i2c write");
    return 0;
}
static void dl(void *c, uint32_t u) { (void)c; (void)u; }
static void lg(void *c, const char *s, uint32_t v) { (void)c; (void)s; (void)v; }

static gp_result run(model *m, int go, uint32_t *b)
{
    gp_io io = { m, rd, wr, ird, iwr, dl, lg, test_page, 0x90000000u, ps, tk, 19200000u, low_page, 0x91000000u, pram, 2, sync_page };
    return gp_run(&io, go, b);
}
static int same_state(const model *m)
{
    return m->clk_x == initial.clk_x && m->rst_x == initial.rst_x && m->pllp == initial.pllp &&
           m->clamp == initial.clamp && m->vout == initial.vout && m->gpio == initial.gpio && m->ctrl1 == initial.ctrl1 && m->ctrl2 == initial.ctrl2 && m->dvs == initial.dvs;
}

int main(void)
{
    uint32_t b;
    int total, i, n = 0;
    model m = initial;

    assert(run(&m, 0, &b) == GP_CHECKS_PASSED && m.writes == 0); n++;
    m = initial;
    assert(run(&m, 1, &b) == GP_OK && b == 0x12B000A1 && same_state(&m) && !m.forbidden && m.gated_release); n++;
    total = m.writes;

#define REFUSE(field, value, expect) do { m = initial; m.field = value; \
        assert(run(&m, 1, &b) == expect && m.writes == 0 && !m.forbidden); n++; } while (0)
    REFUSE(hidrev, 0x00022217, GP_WRONG_SOC);
    REFUSE(rst_x, 0, GP_NOT_IDLE);
    REFUSE(clamp, 0, GP_NOT_IDLE);
    REFUSE(clk_h, 0, GP_CLOCK_OFF);
    REFUSE(id, 0x00, GP_PMIC_MISMATCH);
    REFUSE(vout, 0xbf, GP_PMIC_MISMATCH);
    REFUSE(vout, 0x50, GP_PMIC_MISMATCH);
    REFUSE(gpio, 0x09, GP_PMIC_MISMATCH);
    REFUSE(ame, 0x5c, GP_PMIC_MISMATCH);

    /* drop each write in turn: either the fault is seen, and the GPU is never touched in a bad state */
    for (i = 1; i <= total; i++) {
        gp_result r;
        m = initial;
        m.fail_at = i;
        r = run(&m, 1, &b);
        assert(!m.forbidden);
        assert(r != GP_OK || same_state(&m));
        if (r != GP_RESTORE_FAILED) assert(same_state(&m));
        n++;
    }
    m = initial; m.boot0 = 0xffffffffu;
    assert(run(&m, 1, &b) == GP_NO_ANSWER && same_state(&m)); n++;
    m = initial;
    assert(run(&m, GP_INFO, &b) == GP_OK && same_state(&m) && m.pmc_en == initial.pmc_en && !m.started); n++;
    m = initial;
    assert(run(&m, GP_FALCON, &b) == GP_OK && m.started && m.pmc_en == initial.pmc_en && same_state(&m) && !m.forbidden); n++;
    total = m.writes;
    m = initial; m.secure_block = 1;
    assert(run(&m, GP_FALCON, &b) == GP_FALCON_NO_RUN && same_state(&m) && m.pmc_en == initial.pmc_en); n++;
    m = initial; m.falcon_ver = 4;
    assert(run(&m, GP_FALCON, &b) == GP_FALCON_NO_RUN && !m.started && same_state(&m)); n++;
    m = initial; m.boot0 = 0x13000000u;
    assert(run(&m, GP_FALCON, &b) == GP_OK && !m.started && same_state(&m)); n++;
    m = initial;
    assert(run(&m, GP_DUMP, &b) == GP_OK && m.pmc_en == initial.pmc_en && same_state(&m) && !m.forbidden); n++;
    m = initial; m.secure_block = 1;
    assert(run(&m, GP_DUMP, &b) == GP_FALCON_NO_RUN && same_state(&m) && m.pmc_en == initial.pmc_en); n++;
    m = initial;
    assert(run(&m, GP_FECS, &b) == GP_OK && m.ring && m.gr_started == 3 && m.pmc_en == initial.pmc_en && same_state(&m) && !m.forbidden); n++;   /* retry after ring init */
    m = initial; m.secure_block = 1;
    assert(run(&m, GP_FECS, &b) == GP_FALCON_NO_RUN && m.ring && m.pmc_en == initial.pmc_en && same_state(&m)); n++;
    m = initial;
    assert(run(&m, GP_RING, &b) == GP_OK && m.ring && m.gr_started == 2 && same_state(&m) && !m.forbidden); n++;
    m = initial; m.lenient = 1;
    assert(run(&m, GP_MMIO, &b) == GP_OK && m.s409800 == 0x57344321u && m.s502800 == 0x13572468u &&
           m.s41a800 == 0x24681357u && same_state(&m) && m.pmc_en == initial.pmc_en && !m.forbidden); n++;
    m = initial; m.secure_block = 1; m.lenient = 1;
    assert(run(&m, GP_MMIO, &b) == GP_FALCON_NO_RUN && same_state(&m) && m.pmc_en == initial.pmc_en); n++;
    m = initial; m.lenient = 1;
    assert(run(&m, GP_SURVEY, &b) == GP_OK && m.ring && same_state(&m) && m.pmc_en == initial.pmc_en && !m.forbidden && !m.started); n++;
    m = initial; m.boot0 = 0x13000000u; m.lenient = 1;
    assert(run(&m, GP_SURVEY, &b) == GP_OK && !m.ring && same_state(&m)); n++;
    assert(m.window == 0);
    m = initial; m.lenient = 1; m.window = 0x123u;                           /* PRAMIN window: used, then put back */
    for (i = 0; i < 16; i++) test_page[i] = 0x57340000u | (uint32_t)i;
    assert(run(&m, GP_SURVEY, &b) == GP_OK && m.pramin_hits == 32 && test_page[0x400] == 0xc0de0000u && test_page[0x40f] == 0xc0de000fu && m.window == 0x123u && !m.forbidden); n++;
    /* soc: nothing is written; gated units are skipped, never read */
    m = initial; m.pg = 1u << 18; m.en_l = (1u << 27) | (1u << 28); m.clk_h |= 1u << 16;
    assert(run(&m, GP_SOC, &b) == GP_OK && m.writes == 0 && !m.forbidden && same_state(&m)); n++;
    m = initial; m.pg = 1u << 18; m.en_l = 1u << 27;                       /* Host1x clock off */
    assert(run(&m, GP_SOC, &b) == GP_OK && m.writes == 0 && !m.forbidden); n++;
    m = initial; m.pg = 0; m.en_l = (1u << 27) | (1u << 28); m.clk_h |= 1u << 16;   /* display partition off */
    assert(run(&m, GP_SOC, &b) == GP_OK && m.writes == 0 && !m.forbidden); n++;
    m = initial; m.pg = 1u << 18; m.en_l = (1u << 27) | (1u << 28); m.rst_l = 1u << 27; m.clk_h |= 1u << 16; m.rst_h = 1u << 16;   /* held in reset */
    assert(run(&m, GP_SOC, &b) == GP_OK && m.writes == 0 && !m.forbidden); n++;
    /* 12/25: SOR0 passed power / clock / reset and froze the console on its first register: logged, never read */
    m = initial; m.pg = (1u << 18) | (1u << 17); m.en_l = (1u << 27) | (1u << 28); m.clk_h |= 1u << 16; m.en_v = 3u << 22;
    assert(run(&m, GP_SOC, &b) == GP_OK && m.writes == 0 && !m.forbidden); n++;
    m = initial; m.lenient = 1;                                             /* nv: ring + enable bits only, all restored */
    assert(run(&m, GP_NV, &b) == GP_OK && m.ring && same_state(&m) && m.pmc_en == initial.pmc_en && !m.forbidden && !m.started); n++;
    m = initial; m.hidrev = 0x00022217;
    assert(run(&m, GP_SOC, &b) == GP_WRONG_SOC && m.writes == 0); n++;
    /* pramin: the visible page is written both ways, the blind one is only read; window and power restored */
    m = initial; m.lenient = 1; m.window = 0x123u;
    assert(run(&m, GP_PRAMIN, &b) == GP_OK && m.ring && same_state(&m) && m.pmc_en == initial.pmc_en && !m.forbidden && !m.started &&
           m.window == 0x123u && m.mc_int == 0 && pram_page[0x400] == 0xc0de0000u && pram_page[0x40f] == 0xc0de000fu && pram_blind[0x400] == 0); n++;
    /* mc: the latched error is logged then cleared, window put back, no write to RAM, power state restored */
    m = initial; m.lenient = 1; m.window = 0x123u; m.mc_int = 0x40;
    for (i = 0; i < 16; i++) test_page[i] = 0x57340000u | (uint32_t)i;
    for (i = 0; i < 4; i++) low_page[i] = 0x10574000u | (uint32_t)i;
    test_page[0x400] = 0;
    assert(run(&m, GP_MC, &b) == GP_OK && m.ring && same_state(&m) && m.pmc_en == initial.pmc_en && !m.forbidden && !m.started &&
           m.window == 0x123u && m.mc_int == 0 && m.mc_clears == 2 && m.pramin_hits == 4 && test_page[0x400] == 0); n++;
    /* pmu: power on, read only; the only extra writes are PMC_ENABLE on and back; no code / data port, no program */
    m = initial;
    assert(run(&m, GP_INFO, &b) == GP_OK); total = m.writes;
    m = initial;
    assert(run(&m, GP_PMU, &b) == GP_OK && m.writes == total + 2 && !m.started && !m.ring && !m.dport && !m.iport &&
           m.pmc_en == initial.pmc_en && same_state(&m) && !m.forbidden); n++;
    m = initial; m.boot0 = 0x13000000u;
    assert(run(&m, GP_PMU, &b) == GP_OK && same_state(&m)); n++;
    /* repeat: ten full go cycles, the same writes each time; a dropped write in the second cycle stops the run */
    m = initial;
    assert(run(&m, GP_GO, &b) == GP_OK); total = m.writes;
    m = initial;
    assert(run(&m, GP_REPEAT, &b) == GP_OK && m.writes == total * GP_REPEAT_CYCLES && same_state(&m) && !m.forbidden); n++;
    m = initial; m.fail_at = total + 1;
    assert(run(&m, GP_REPEAT, &b) != GP_OK && m.writes < total * 3 && !m.forbidden); n++;
    m = initial; m.hidrev = 0x00022217;
    assert(run(&m, GP_REPEAT, &b) == GP_WRONG_SOC && m.writes == 0); n++;
    m = initial;
    assert(run(&m, GP_FALCON, &b) == GP_OK); total = m.writes;
    /* dma: bind, both directions, engine reset and PMC_ENABLE restored; no program is started */
    m = initial; m.window = 0x123u;
    assert(run(&m, GP_DMA, &b) == GP_OK && m.xfers == 4 && m.virt_xfers == 2 && !m.mmu_ctrl && !m.dbg[0] && !m.dbg[1] && !m.dbg[2] && !m.started && !m.iport && !m.bound && pram_page[0x3000 / 4 + 63] == (0xe5b00000u | 63u) &&
           m.pmc_en == initial.pmc_en && m.window == 0x123u && m.elpg == initial.elpg && same_state(&m) && !m.forbidden); n++;
    m = initial; m.no_bind = 1;                          /* bind not acknowledged: no transfer */
    assert(run(&m, GP_DMA, &b) == GP_OK && m.xfers == 0 && m.pmc_en == initial.pmc_en && same_state(&m)); n++;
    m = initial; m.window = 0x123u; m.blind = 1;                            /* GPU cannot read our pages: the engine is not touched */
    assert(run(&m, GP_DMA, &b) == GP_OK && m.xfers == 0 && !m.itfen && m.window == 0x123u && same_state(&m)); n++;
    m = initial; m.stuck = 1;                            /* transfer never idle: snapshot is read-only, state restored */
    assert(run(&m, GP_DMA, &b) == GP_OK && m.pmc_en == initial.pmc_en && m.elpg == initial.elpg && same_state(&m) && !m.forbidden); n++;
    /* dma under every hypothesis, plus units that refuse to turn on: whatever happens, everything is put back,
     * RAM outside our page is untouched and a hung request is blocked at the MC before the engine is reset */
    {
        static const uint32_t stick[] = { 0, 1u << 2, 1u << 3, 1u << 20, 1u << 29 };
        uint32_t need, k;
        for (need = 0; need < 32; need++) for (k = 0; k < 5; k++) {
            int ok;
            m = initial; m.window = 0x123u; sim_reset(need); sim.no_stick = stick[k]; sim.flush = 0x1234u;
            memset((void *)pram_page, 0, sizeof(pram_page)); memset((void *)pram_blind, 0, sizeof(pram_blind));
            assert(run(&m, GP_DMA, &b) == GP_OK && !m.forbidden && same_state(&m));
            assert(m.pmc_en == initial.pmc_en && m.elpg == initial.elpg && m.window == 0x123u && sim.hot == 0);
            assert(sim.hung ? sim.blocked_at_reset : 1);
            ok = !(need & NEED_NEVER) && !((need & (NEED_UNITS | NEED_RING)) && stick[k]);
            assert(m.xfers == (ok ? ((need & NEED_VIRT) ? 2 : 4) : 0) && m.virt_xfers == (ok ? 2 : 0));
            for (i = 0; i < 0x1000; i++) assert(pram_blind[i < 0x410 ? i : 0] == 0);
            if (!stick[k]) assert(sim.flush == 0x1234u);
            n++;
        }
        sim_reset(NEED_ELPG | NEED_UNITS | NEED_RING);
        m = initial; sim.asid = 0x80000000u;                  /* console value: physical DMA below bit 34 still runs */
        assert(run(&m, GP_DMA, &b) == GP_OK && m.xfers == 4 && same_state(&m) && m.pmc_en == initial.pmc_en); n++;
        sim_reset(NEED_ELPG | NEED_UNITS | NEED_RING);
    }
    printf("gpuping host test: %d cases PASS (%d hardware writes on the falcon success path)\n", n, total);
    return 0;
}
