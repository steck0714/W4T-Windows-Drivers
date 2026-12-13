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
} model;

static const model initial = { 0x00022117, 1u << 15, 0x23020780, 0x01E42049, 0x00030000, 1, 0x12B000A1,
                               0x3f, 0x02, 0x12, 0x1c, 0, 0, 0, 0xbf, 0x02, 0x9d, 0 };
static int dropped(model *m) { return ++m->writes == m->fail_at; }
static int powered(const model *m) { return (m->vout & 0x80) && (m->gpio & 0x0b) == 0x09; }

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
    case 0x57000000:   /* touching the GPU unpowered / clamped / in reset would hang a real console */
        if (!powered(m) || m->clamp || (m->rst_x & (1u << 24)) || !(m->clk_x & (1u << 24))) m->forbidden++;
        return m->boot0;
    }
    assert(!"unexpected read");
    return 0;
}
static void wr(void *c, uint32_t a, uint32_t v)
{
    model *m = c;
    if (a == 0x7000e6d4 && !(v & 1) && !powered(m)) m->forbidden++;   /* unclamp with the rail off */
    if (dropped(m)) return;
    switch (a) {
    case 0x60006284: m->clk_x |= v; break;
    case 0x60006288: m->clk_x &= ~v; break;
    case 0x60006290: m->rst_x |= v; break;
    case 0x60006294: if (!(m->clk_x & v)) m->gated_release = 1; m->rst_x &= ~v; break;
    case 0x6000667c: m->pllp = v; break;
    case 0x7000e6d4: m->clamp = v; break;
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
    else if (d == 0x1c && r == 2) m->ctrl1 = v;
    else if (d == 0x1c && r == 3) m->ctrl2 = v;
    else if (d == 0x3c && r == 0x3c) {
        /* the enable pin may only go high once the regulator is configured */
        if ((v & 0x08) && !(v & 0x02) && (m->ctrl1 != 0xb0 || m->ctrl2 != 0xc1)) m->forbidden++;
        m->gpio = v;
    }
    else assert(!"unexpected i2c write");
    return 0;
}
static void dl(void *c, uint32_t u) { (void)c; (void)u; }
static void lg(void *c, const char *s, uint32_t v) { (void)c; (void)s; (void)v; }

static gp_result run(model *m, int go, uint32_t *b)
{
    gp_io io = { m, rd, wr, ird, iwr, dl, lg };
    return gp_run(&io, go, b);
}
static int same_state(const model *m)
{
    return m->clk_x == initial.clk_x && m->rst_x == initial.rst_x && m->pllp == initial.pllp &&
           m->clamp == initial.clamp && m->vout == initial.vout && m->gpio == initial.gpio && m->ctrl1 == initial.ctrl1 && m->ctrl2 == initial.ctrl2;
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
    REFUSE(dvs, 0xd0, GP_PMIC_MISMATCH);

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
    printf("gpuping host test: %d cases PASS (%d hardware writes on the success path)\n", n, total);
    return 0;
}
