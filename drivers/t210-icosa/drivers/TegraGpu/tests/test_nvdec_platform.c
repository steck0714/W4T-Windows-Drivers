/* SPDX-License-Identifier: MIT */
/* CPU-only ownership/failure model, never proof of hardware DMA or clocks. */
#include "t210_nvdec.h"
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(c) do { if (!(c)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++failures; \
} } while (0)

#define VIDEO_POWER (3u << 25)
#define VIDEO_CLOCK (3u << 2)
#define NVDEC_FLUSH (1u << 5)
#define CHANNEL 11u
#define CH_BASE (CHANNEL * 0x4000u)
#define SYNCPT 31u
#define SYNC_OFFSET (0x2100u + 0xf80u + SYNCPT * 4u)

static struct model {
    uint32_t pmc[0x1000/4], car[0x1000/4], mc[0x1000/4];
    uint32_t host[0x40000/4], nvdec[0x40000/4];
    uint32_t *push;
    uint32_t push_bytes;
    unsigned writes, pmc_writes, host_writes, mbist_writes, global_clock_writes;
    unsigned acquire_calls, release_calls, status_reads;
    uint32_t drop_host_write;
    bool held, acquire_fail, release_fail, source_fail, gate_clear_fail;
    bool reset_fail, mc_hang, mc_pulse, submit_hang, get_reset_fail;
    /* Erista cold power-up model: PMC toggle/clamp writes and the CAR X bank /
     * 0x554 override are legal only here, and only in the L4T order. */
    bool cold_mode, toggle_stuck, clamp_fail, x_enable_fail, y_enable_fail, ovr_stuck;
    uint32_t clamp_fail_only;   /* 0: every partition, else only this REMOVE_CLAMPING value */
    uint32_t initial_x, initial_y, initial_ovr, pmc_seq[8];
    unsigned toggle_writes, clamp_writes, ovr_writes, gate_writes;
} m;

static uint32_t own_of(uint32_t id) { return id == 25 ? 1u << 2 : 1u << 3; }

static uint32_t *regs(enum tg_nvdec_aperture ap)
{
    switch (ap) {
    case TG_NVDEC_AP_NVDEC: return m.nvdec;
    case TG_NVDEC_AP_HOST1X: return m.host;
    case TG_NVDEC_AP_PMC: return m.pmc;
    case TG_NVDEC_AP_CAR: return m.car;
    case TG_NVDEC_AP_MC: return m.mc;
    }
    return NULL;
}

static uint32_t model_read(void *ctx, enum tg_nvdec_aperture ap, uint32_t off)
{
    CHECK(ctx == &m);
    if (ap == TG_NVDEC_AP_HOST1X) CHECK(m.held);
    if (ap == TG_NVDEC_AP_MC && off == 0x974) {
        ++m.status_reads;
        if (m.mc_pulse) return m.status_reads % 4 ? NVDEC_FLUSH : 0;
    }
    uint32_t *r = regs(ap);
    CHECK(r && off < (ap <= TG_NVDEC_AP_HOST1X ? 0x40000u : 0x1000u));
    return r ? r[off/4] : UINT32_MAX;
}

static void model_write(void *ctx, enum tg_nvdec_aperture ap, uint32_t off, uint32_t v)
{
    CHECK(ctx == &m); ++m.writes;
    uint32_t *r = regs(ap);
    CHECK(r != NULL);
    if (!r) return;
    if (m.cold_mode && (ap == TG_NVDEC_AP_PMC ||
        (ap == TG_NVDEC_AP_CAR && off != 0x698 &&
         !((off == 0x29c || off == 0x2a0 || off == 0x2a8 || off == 0x2ac) && v == (1u << 2)))))
        CHECK(tg_nvdec_platform_cold_write_allowed(ap, off, v, r[off/4])); /* adapter policy admits every cold write */
    if (m.cold_mode && ap == TG_NVDEC_AP_MC && off == 0x970 && v != r[off/4])
        CHECK(tg_nvdec_platform_cold_write_allowed(ap, off, v, r[off/4]));
    if (ap == TG_NVDEC_AP_PMC) {
        ++m.pmc_writes;
        if (!m.cold_mode || (off != 0x30 && off != 0x34)) {
            CHECK(false);
        } else if (off == 0x30) {
            const uint32_t id = v & 0x1f;
            CHECK((v & (1u << 8)) && (id == 25 || id == 26));
            if (m.pmc[0x38/4] & (1u << id)) {        /* L4T powergate_module(): flushed, clock off */
                CHECK(m.mc[0x974/4] & (id == 25 ? 1u << 5 : 1u << 8));
                CHECK(!(m.car[0x298/4] & own_of(id)));
                ++m.gate_writes;
            } else {
                CHECK(!(m.car[0x298/4] & own_of(id)));   /* partition clock still off */
                if (m.toggle_writes < 8) m.pmc_seq[m.toggle_writes] = id;
                ++m.toggle_writes;
            }
        } else {
            const uint32_t id = v == (1u << 26) ? 26 : 25;
            CHECK(v == (1u << 25) || v == (1u << 26));
            CHECK(m.pmc[0x38/4] & v);                /* already powered */
            CHECK(m.car[0x298/4] & own_of(id));      /* clock on */
            CHECK(m.car[0x2a4/4] & own_of(id));      /* reset asserted */
            ++m.clamp_writes;
        }
    }
    if (ap == TG_NVDEC_AP_CAR && off == 0x554) {
        if (!m.cold_mode) { ++m.mbist_writes; CHECK(false); }
        else {
            ++m.ovr_writes;
            if ((v & ~r[off/4]) & 0x80000200u) {     /* setting the override */
                CHECK((m.car[0x280/4] & 0x180u) == 0x180u);
                CHECK((m.car[0x298/4] & 0x300u) == 0x300u);
                CHECK((m.car[0x298/4] & 0xcu) == 0xcu);
                /* L4T: this partition's MC hot-reset bit is already released. */
                CHECK(m.toggle_writes && !(m.mc[0x970/4] & (m.pmc_seq[m.toggle_writes - 1] == 25 ? 1u << 5 : 1u << 8)));
            }
            if (m.ovr_stuck) return;
        }
    }
    if (m.cold_mode && ap == TG_NVDEC_AP_CAR && off == 0x288) CHECK(!(v & m.initial_x));
    if (m.cold_mode && ap == TG_NVDEC_AP_CAR && off == 0x2a0) CHECK(!(v & m.initial_y));
    if (m.cold_mode && ap == TG_NVDEC_AP_CAR && off == 0x2ac) {
        for (uint32_t id = 25; id <= 26; ++id)       /* release only once usable */
            if (v & own_of(id)) CHECK((m.pmc[0x38/4] & (1u << id)) && !(m.pmc[0x2c/4] & (1u << id)));
    }
    if (ap == TG_NVDEC_AP_CAR && (off == 0x010 || off == 0x320 || off == 0x324)) {
        ++m.global_clock_writes; CHECK(false);
    }
    if (ap == TG_NVDEC_AP_CAR && off == 0x698 && m.source_fail) return;
    if (ap == TG_NVDEC_AP_HOST1X) {
        ++m.host_writes; CHECK(m.held); CHECK(off != SYNC_OFFSET);
        if (off == 0x21ac) CHECK(!((r[off/4] ^ v) & ~(1u << CHANNEL)));
        else if (off == 0x21b0) CHECK(v == (1u << CHANNEL));
        else CHECK(off == CH_BASE+0x14u || off == CH_BASE+0x18u ||
                   off == CH_BASE+0x20u || off == CH_BASE+0x24u || off == CH_BASE+0x98u);
        if (off == m.drop_host_write) return;
    }
    r[off/4] = v;
    if (m.cold_mode && ap == TG_NVDEC_AP_PMC && off == 0x30 && !m.toggle_stuck) {
        const uint32_t b = 1u << (v & 0x1f);         /* PMC accepts and toggles the partition */
        if (m.pmc[0x38/4] & b) { m.pmc[0x38/4] &= ~b; m.pmc[0x2c/4] |= b; }
        else m.pmc[0x38/4] |= b;
        m.pmc[0x30/4] = 0;
    }
    if (m.cold_mode && ap == TG_NVDEC_AP_PMC && off == 0x34 &&
        !(m.clamp_fail && (!m.clamp_fail_only || v == m.clamp_fail_only)))
        m.pmc[0x2c/4] &= ~v;
    if (ap == TG_NVDEC_AP_CAR && off == 0x284 && !m.x_enable_fail) m.car[0x280/4] |= v;
    if (ap == TG_NVDEC_AP_CAR && off == 0x288) m.car[0x280/4] &= ~v;
    if (ap == TG_NVDEC_AP_CAR && off == 0x29c && !m.y_enable_fail) m.car[0x298/4] |= v;
    if (ap == TG_NVDEC_AP_CAR && off == 0x2a0 && !m.gate_clear_fail) m.car[0x298/4] &= ~v;
    if (ap == TG_NVDEC_AP_CAR && off == 0x2a8 && !m.reset_fail) m.car[0x2a4/4] |= v;
    if (ap == TG_NVDEC_AP_CAR && off == 0x2ac) m.car[0x2a4/4] &= ~v;
    if (ap == TG_NVDEC_AP_MC && off == 0x970 && !m.mc_hang) m.mc[0x974/4] = v;
    if (ap == TG_NVDEC_AP_HOST1X && off == 0x21b0 && (v & (1u << CHANNEL)))
        m.host[CH_BASE/4] |= 1u << 11;
    if (ap == TG_NVDEC_AP_HOST1X && off == CH_BASE + 0x24 &&
        (v & 7u) == 7u && !m.get_reset_fail)
        m.host[(CH_BASE+0x1c)/4] = m.host[(CH_BASE+0x18)/4];
    if (ap == TG_NVDEC_AP_HOST1X && off == CH_BASE + 0x18 && v == 16u) {
        uint64_t start = m.host[(CH_BASE+0x14)/4];
        uint64_t end = m.host[(CH_BASE+0x20)/4];
        /* END bounds the offset/prefetch space, not an absolute address.
         * The modeled allocation must cover it before completion is modeled. */
        if (end < v || end > m.push_bytes ||
            start + end > UINT64_C(0x100000000)) { CHECK(false); return; }
        CHECK(m.push && m.push[3] == 0x20000000u);
        if (!m.submit_hang) ++m.host[SYNC_OFFSET/4];
    }
}

static void model_delay(void *ctx, uint32_t us) { CHECK(ctx == &m && us <= 100u); }
static bool acquire_clock(void *ctx)
{
    CHECK(ctx == &m && !m.held); ++m.acquire_calls;
    /* Include failure after the provider took a reference. */
    m.held = true;
    return !m.acquire_fail;
}
static bool release_clock(void *ctx)
{
    CHECK(ctx == &m && m.held); ++m.release_calls;
    CHECK(!(m.car[0x298/4] & (1u << 2)));
    CHECK(m.car[0x2a4/4] & (1u << 2));
    if (m.release_fail) return false;
    m.held = false;
    return true;
}
static bool clock_live(void *ctx) { CHECK(ctx == &m); return m.held; }
static const struct tg_nvdec_platform_io io = {&m, model_read, model_write, model_delay};
static const struct tg_nvdec_platform_owner owner = {
    &m, 0x00012127u, 0x48005504u, acquire_clock, release_clock, clock_live, false
};
static void prepare(void)
{
    memset(&m, 0, sizeof(m));
    /* Power/CAR from resource preflight and STOP/CFEMPTY from native admission.
     * These model values do not establish that a new ring executes on hardware. */
    m.pmc[0x38/4] = 0x3ffecf4d;
    m.car[0x298/4] = 0x342;
    m.car[0x2a4/4] = 0x0fe9d09d;
    m.car[0x698/4] = 0xe0000000;
    m.car[0x69c/4] = 0xe0000000;
    m.mc[0x970/4] = m.mc[0x974/4] = 4;
    m.host[CH_BASE/4] = 1u << 11;
    m.host[(CH_BASE+0x24)/4] = 1u;
}
static enum tg_nvdec_platform_result start(struct tg_nvdec_platform *p)
{ return tg_nvdec_platform_init(&io, p, CHANNEL, SYNCPT, &owner); }
static void retained_boot_state(void)
{
    CHECK((m.pmc[0x38/4] & VIDEO_POWER) == VIDEO_POWER);
    CHECK(!(m.pmc[0x2c/4] & VIDEO_POWER));
    CHECK(!(m.car[0x298/4] & VIDEO_CLOCK));
    CHECK((m.car[0x2a4/4] & VIDEO_CLOCK) == VIDEO_CLOCK);
    CHECK(m.car[0x698/4] == 0xe0000000 && m.car[0x69c/4] == 0xe0000000);
    CHECK(!m.pmc_writes && !m.mbist_writes && !m.global_clock_writes);
}
static void test_inherited_and_submit(void)
{
    struct tg_nvdec_platform p = {0};
    uint32_t gather[8] = {0}, push[16 * 1024 + 2] = {0}, expected = 0, observed = 0;
    prepare(); m.push = push; m.push_bytes = 16u * 1024u + 4u;
    /* Actual first-use snapshot: no software queue exists yet. The stopped
     * channel's old pointers are not completion evidence for our new ring. */
    m.host[(CH_BASE+0x14)/4] = 0x108e00a8u;
    m.host[(CH_BASE+0x18)/4] = 0;
    m.host[(CH_BASE+0x1c)/4] = 0x00121010u;
    m.host[(CH_BASE+0x20)/4] = 0xa800a800u;
    /* Preserve the unrelated stopped channel observed on the native board. */
    m.host[0]=0x80100840u; m.host[0x18/4]=0; m.host[0x1c/4]=0x21d84cf0u; m.host[0x24/4]=1;
    m.host[0x21ac/4]=1u; /* another channel's command-processor stop bit */
    CHECK(start(&p) == TG_NVDEC_PLATFORM_OK);
    CHECK(p.active && p.nvdec_clock && p.host1x_clock && p.host1x_lease);
    CHECK(m.host[(CH_BASE+0x1c)/4] == 0x00121010u && !m.host[SYNC_OFFSET/4]);
    CHECK(m.car[0x298/4] & (1u << 2));
    CHECK(m.car[0x698/4] == 0x80000002u); /* PLLP OUT0 / 2 */
    CHECK(!(m.car[0x2a4/4] & (1u << 2)) && (m.car[0x2a4/4] & (1u << 3)));
    const unsigned writes = m.writes;
    CHECK(start(&p) == TG_NVDEC_PLATFORM_OWNERSHIP && m.writes == writes && m.acquire_calls == 1);
    CHECK(tg_nvdec_host1x_submit(&io, &p, gather, 5, 0x90000000,
          push, 0x80000000, 16u * 1024u, 100, &expected, &observed) == TG_NVDEC_PLATFORM_OK);
    CHECK(expected == 1 && observed == 1 && push[0] == 0x3c00 && push[1] == 0x60000005);
    CHECK(m.host[(CH_BASE+0x20)/4] == 0x4004u);
    CHECK(push[3] == 0x20000000 && push[4096] == 0x50000000);
    m.submit_hang = true;
    CHECK(tg_nvdec_host1x_submit(&io, &p, gather, 5, 0x90000000,
          push, 0x80000000, 16u * 1024u, 2, &expected, &observed) == TG_NVDEC_PLATFORM_TIMEOUT);
    CHECK(observed == 1 && m.host[(CH_BASE+0x24)/4] == 1);
    CHECK(tg_nvdec_host1x_submit(&io, &p, gather, 5, 0x190000000ULL,
          push, 0x80000000, 16u * 1024u, 2, &expected, &observed) == TG_NVDEC_PLATFORM_ARGUMENT);
    CHECK(tg_nvdec_host1x_submit(&io, &p, gather, 5, 0x90000000,
          push, 0x180000000ULL, 16u * 1024u, 2, &expected, &observed) == TG_NVDEC_PLATFORM_ARGUMENT);
    /* Independent clients changed unrelated bits after our snapshot. */
    m.car[0x298/4] |= 1u << 15; m.mc[0x970/4] |= 1u << 12;
    CHECK(tg_nvdec_platform_shutdown(&io, &p) == TG_NVDEC_PLATFORM_OK);
    CHECK(!p.captured && !p.active && !m.held && m.release_calls == 1);
    CHECK(m.car[0x298/4] & (1u << 15)); CHECK(m.mc[0x970/4] == (4 | (1u << 12)));
    retained_boot_state(); CHECK(m.status_reads >= 5);
    const unsigned stopped_writes = m.writes;
    CHECK(tg_nvdec_platform_shutdown(&io, &p) == TG_NVDEC_PLATFORM_OK && m.writes == stopped_writes);
    /* A retired timed-out ring must not prevent the same reserved channel
     * from being acquired for a later decoder session. */
    CHECK(start(&p) == TG_NVDEC_PLATFORM_OK);
    CHECK(tg_nvdec_platform_shutdown(&io, &p) == TG_NVDEC_PLATFORM_OK);
    CHECK(m.host[0]==0x80100840u && !m.host[0x18/4] && m.host[0x1c/4]==0x21d84cf0u && m.host[0x24/4]==1);
    CHECK(m.host[0x21ac/4] & 1u);
    retained_boot_state();
}
static void test_refuse_foreign_or_unknown_state(void)
{
    for (unsigned bad = 0; bad < 15; ++bad) {
        struct tg_nvdec_platform p = {0}; prepare();
        if (bad == 0) m.pmc[0x38/4] &= ~(1u << 25);
        if (bad == 1) m.pmc[0x38/4] &= ~(1u << 26);
        if (bad == 2) m.pmc[0x2c/4] = 1u << 25;
        if (bad == 3) m.pmc[0x2c/4] = 1u << 26;
        if (bad == 4) m.pmc[0x30/4] = 1u << 8;
        if (bad == 5) m.car[0x298/4] |= 1u << 2;
        if (bad == 6) m.car[0x298/4] |= 1u << 3;
        if (bad == 7) m.car[0x2a4/4] &= ~(1u << 2);
        if (bad == 8) m.car[0x2a4/4] &= ~(1u << 3);
        if (bad == 9) m.car[0x698/4] = UINT32_MAX;
        if (bad == 10) m.host[CH_BASE/4] = 0;
        if (bad == 11) m.host[(CH_BASE+0x24)/4] = 0; /* running, even GET==PUT */
        if (bad == 12) m.host[(CH_BASE+0x24)/4] = UINT32_MAX;
        if (bad == 13) m.host[(CH_BASE+0x24)/4] = 5; /* init in progress */
        if (bad == 14) m.host[CH_BASE/4] = UINT32_MAX;
        CHECK(start(&p) != TG_NVDEC_PLATFORM_OK);
        CHECK(!m.writes && !p.active);
        CHECK(tg_nvdec_platform_shutdown(&io, &p) == TG_NVDEC_PLATFORM_OK && !m.held);
        CHECK(m.acquire_calls == (bad >= 10 ? 1u : 0u));
    }
    struct tg_nvdec_platform p = {0}; struct tg_nvdec_platform_owner invalid = owner;
    prepare(); invalid.hidrev = 0x2130;
    CHECK(tg_nvdec_platform_init(&io, &p, CHANNEL, SYNCPT, &invalid) == TG_NVDEC_PLATFORM_UNSUPPORTED);
    /* Erista is admitted only with the same inherited-idle state; a cold
     * (power-gated) partition still fails without any write. */
    invalid = owner; invalid.hidrev = 0x2110;
    {
        struct tg_nvdec_platform pe = {0};
        enum tg_nvdec_platform_result r = tg_nvdec_platform_init(&io, &pe, CHANNEL, SYNCPT, &invalid);
        CHECK(r == TG_NVDEC_PLATFORM_OK);
        CHECK(tg_nvdec_platform_shutdown(&io, &pe) == TG_NVDEC_PLATFORM_OK && !m.held);
    }
    prepare(); invalid = owner; invalid.hidrev = 0x2110;
    invalid = owner; invalid.pllp_base = 0;
    CHECK(tg_nvdec_platform_init(&io, &p, CHANNEL, SYNCPT, &invalid) == TG_NVDEC_PLATFORM_CLOCK);
    invalid = owner; invalid.acquire_host1x = NULL;
    CHECK(tg_nvdec_platform_init(&io, &p, CHANNEL, SYNCPT, &invalid) == TG_NVDEC_PLATFORM_ARGUMENT);
    CHECK(!m.writes && !m.acquire_calls);
}
/* Erista cold boot: both partitions power-gated and clamped, resets asserted,
 * video clocks gated. Variant bit0: mc_capa (X bit 7) already on; bit1: CAR
 * override bit 9 already set; bit2: mc_cdpa/mc_ccpa (Y bits 8/9) already off. */
static void prepare_cold(unsigned variant)
{
    prepare();
    m.cold_mode = true;
    m.pmc[0x38/4] &= ~VIDEO_POWER;
    m.pmc[0x2c/4] = VIDEO_POWER;
    m.car[0x280/4] = variant & 1u ? 1u << 7 : 0;
    if (variant & 8u) m.mc[0x970/4] |= (1u << 5) | (1u << 8);   /* both clients flushed while gated */
    m.car[0x554/4] = variant & 2u ? 1u << 9 : 0x10u;
    if (variant & 4u) m.car[0x298/4] &= ~0x300u;
    m.initial_x = m.car[0x280/4];
    m.initial_y = m.car[0x298/4];
    m.initial_ovr = m.car[0x554/4];
}
static struct tg_nvdec_platform_owner cold_owner(uint32_t hidrev)
{
    struct tg_nvdec_platform_owner o = owner;
    o.hidrev = hidrev; o.allow_erista_cold_power = true;
    return o;
}
static void cold_idle_state(void)
{
    CHECK((m.pmc[0x38/4] & VIDEO_POWER) == VIDEO_POWER);
    CHECK(!(m.pmc[0x2c/4] & VIDEO_POWER) && !(m.pmc[0x30/4] & (1u << 8)));
    CHECK(m.car[0x298/4] == m.initial_y);           /* only gates we enabled were cleared */
    CHECK(m.car[0x280/4] == m.initial_x);
    CHECK((m.car[0x2a4/4] & VIDEO_CLOCK) == VIDEO_CLOCK);
    CHECK(m.car[0x554/4] == m.initial_ovr);
    CHECK(m.mc[0x970/4] == 4);                      /* both hot-reset bits released, foreign bit kept */
    CHECK(!m.global_clock_writes && !m.mbist_writes);
}
static void test_erista_cold_power(void)
{
    const uint32_t erista = 0x00012114u;
    for (unsigned variant = 0; variant < 16; ++variant) {
        struct tg_nvdec_platform p = {0};
        struct tg_nvdec_platform_owner o = cold_owner(erista);
        prepare_cold(variant);
        CHECK(tg_nvdec_platform_init(&io, &p, CHANNEL, SYNCPT, &o) == TG_NVDEC_PLATFORM_OK);
        CHECK(p.active && p.nvdec_clock && p.host1x_lease);
        /* L4T order NVJPG then NVDEC, each: toggle, clamp removal, SLCG set + restore. */
        CHECK(m.toggle_writes == 2 && m.pmc_seq[0] == 26 && m.pmc_seq[1] == 25);
        CHECK(m.clamp_writes == 2 && m.ovr_writes == 4);
        CHECK(m.pmc_writes == 4);
        CHECK(tg_nvdec_platform_shutdown(&io, &p) == TG_NVDEC_PLATFORM_OK && !m.held);
        cold_idle_state();
        /* The pair now looks inherited: a second session needs no PMC write. */
        const unsigned pmc_writes = m.pmc_writes;
        CHECK(tg_nvdec_platform_init(&io, &p, CHANNEL, SYNCPT, &o) == TG_NVDEC_PLATFORM_OK);
        CHECK(m.pmc_writes == pmc_writes && m.ovr_writes == 4);
        CHECK(tg_nvdec_platform_shutdown(&io, &p) == TG_NVDEC_PLATFORM_OK);
        cold_idle_state();
    }
    {   /* Opt-in only: the same cold state with the flag clear changes nothing. */
        struct tg_nvdec_platform p = {0};
        prepare_cold(0);
        CHECK(start(&p) == TG_NVDEC_PLATFORM_POWER && !m.writes && !m.acquire_calls);
    }
    {   /* Erista only: any other HIDREV with the flag set is refused untouched. */
        const uint32_t others[] = {0x00012127u /* T210B01 */, 0x00012130u /* unknown */};
        for (unsigned i = 0; i < 2; ++i) {
            struct tg_nvdec_platform p = {0};
            struct tg_nvdec_platform_owner o = cold_owner(others[i]);
            prepare_cold(0);
            CHECK(tg_nvdec_platform_init(&io, &p, CHANNEL, SYNCPT, &o) == TG_NVDEC_PLATFORM_UNSUPPORTED);
            CHECK(!m.writes && !m.acquire_calls);
        }
    }
    for (unsigned bad = 0; bad < 5; ++bad) {         /* refused with zero writes (0/1 are the partial pairs, see below) */
        if (bad == 1) continue;   /* NVJPG-only is now completed, see the skip test */
        struct tg_nvdec_platform p = {0};
        struct tg_nvdec_platform_owner o = cold_owner(erista);
        prepare_cold(0);
        if (bad == 0) m.pmc[0x38/4] |= 1u << 25;     /* only NVDEC powered */
        if (bad == 1) m.pmc[0x38/4] |= 1u << 26;     /* only NVJPG powered */
        if (bad == 2) m.pmc[0x30/4] = 1u << 8;       /* PMC toggle busy */
        if (bad == 3) m.car[0x298/4] |= 1u << 2;     /* foreign NVDEC clock */
        if (bad == 4) m.car[0x298/4] |= 1u << 3;     /* foreign NVJPG clock */
        CHECK(tg_nvdec_platform_init(&io, &p, CHANNEL, SYNCPT, &o) != TG_NVDEC_PLATFORM_OK);
        CHECK(!m.writes && !m.acquire_calls && !p.captured);
    }
    {   /* PMC never accepts the toggle: one write, nothing else touched. */
        struct tg_nvdec_platform p = {0};
        struct tg_nvdec_platform_owner o = cold_owner(erista);
        prepare_cold(0); m.toggle_stuck = true;
        CHECK(tg_nvdec_platform_init(&io, &p, CHANNEL, SYNCPT, &o) == TG_NVDEC_PLATFORM_POWER);
        CHECK(m.writes == 1 && m.toggle_writes == 1 && !m.acquire_calls && !p.captured);
        CHECK(m.car[0x298/4] == m.initial_y && !(m.pmc[0x38/4] & VIDEO_POWER));
    }
    {   /* Clamp never clears on the first partition (NVJPG): L4T err_clamp unwinds it,
         * i.e. clocks released, MC flushed, partition power-gated again. A retry works. */
        struct tg_nvdec_platform p = {0};
        struct tg_nvdec_platform_owner o = cold_owner(erista);
        prepare_cold(1); m.clamp_fail = true;
        CHECK(tg_nvdec_platform_init(&io, &p, CHANNEL, SYNCPT, &o) == TG_NVDEC_PLATFORM_POWER);
        CHECK(m.toggle_writes == 1 && m.pmc_seq[0] == 26 && m.clamp_writes == 1 && !m.ovr_writes);
        CHECK(m.gate_writes == 1 && !(m.pmc[0x38/4] & VIDEO_POWER) && (m.pmc[0x2c/4] & VIDEO_POWER) == VIDEO_POWER);
        CHECK(m.mc[0x970/4] & (1u << 8));                      /* flushed before gating */
        CHECK(m.car[0x298/4] == m.initial_y && m.car[0x280/4] == m.initial_x);
        CHECK((m.car[0x2a4/4] & VIDEO_CLOCK) == VIDEO_CLOCK && !m.acquire_calls && !p.captured);
        m.clamp_fail = false;
        CHECK(tg_nvdec_platform_init(&io, &p, CHANNEL, SYNCPT, &o) == TG_NVDEC_PLATFORM_OK);
        CHECK(m.toggle_writes == 3 && m.gate_writes == 1 && m.mc[0x970/4] == 4);
        CHECK(tg_nvdec_platform_shutdown(&io, &p) == TG_NVDEC_PLATFORM_OK);
    }
    {   /* NVJPG completes, NVDEC's clamp never clears: NVDEC is gated back, NVJPG
         * (SLCG already restored) stays powered like in L4T; the retry skips it. */
        struct tg_nvdec_platform p = {0};
        struct tg_nvdec_platform_owner o = cold_owner(erista);
        prepare_cold(2); m.clamp_fail = true; m.clamp_fail_only = 1u << 25;
        CHECK(tg_nvdec_platform_init(&io, &p, CHANNEL, SYNCPT, &o) == TG_NVDEC_PLATFORM_POWER);
        CHECK(m.toggle_writes == 2 && m.clamp_writes == 2 && m.ovr_writes == 2 && m.gate_writes == 1);
        CHECK(m.car[0x554/4] == m.initial_ovr && m.car[0x298/4] == m.initial_y);
        CHECK((m.car[0x2a4/4] & VIDEO_CLOCK) == VIDEO_CLOCK && !m.acquire_calls && !p.captured);
        CHECK((m.pmc[0x38/4] & VIDEO_POWER) == (1u << 26) && (m.pmc[0x2c/4] & (1u << 25)));
        CHECK(m.mc[0x970/4] & (1u << 5));
        m.clamp_fail = false;
        CHECK(tg_nvdec_platform_init(&io, &p, CHANNEL, SYNCPT, &o) == TG_NVDEC_PLATFORM_OK);
        CHECK(m.toggle_writes == 3 && m.pmc_seq[2] == 25 && m.mc[0x970/4] == 4);
        CHECK(tg_nvdec_platform_shutdown(&io, &p) == TG_NVDEC_PLATFORM_OK);
    }
    {   /* Partition clock never comes on (L4T err_clk_on): power-gated again, no clamp write. */
        struct tg_nvdec_platform p = {0};
        struct tg_nvdec_platform_owner o = cold_owner(erista);
        prepare_cold(0); m.y_enable_fail = true;
        CHECK(tg_nvdec_platform_init(&io, &p, CHANNEL, SYNCPT, &o) == TG_NVDEC_PLATFORM_CLOCK);
        CHECK(m.toggle_writes == 1 && m.gate_writes == 1 && !m.clamp_writes && !m.ovr_writes);
        CHECK(!(m.pmc[0x38/4] & VIDEO_POWER) && m.car[0x298/4] == m.initial_y && !p.captured);
    }
    {   /* The MC never acknowledges the flush: no toggle, hot-reset bit restored, stays powered. */
        struct tg_nvdec_platform p = {0};
        struct tg_nvdec_platform_owner o = cold_owner(erista);
        prepare_cold(1); m.clamp_fail = true; m.mc_hang = true;
        CHECK(tg_nvdec_platform_init(&io, &p, CHANNEL, SYNCPT, &o) == TG_NVDEC_PLATFORM_POWER);
        CHECK(m.gate_writes == 0 && (m.pmc[0x38/4] & VIDEO_POWER) == (1u << 26));
        CHECK(!(m.mc[0x970/4] & (1u << 8)) && !p.captured);
    }
    {   /* Already powered NVJPG (unclamped, in reset) is skipped, as in L4T: only NVDEC is toggled. */
        struct tg_nvdec_platform p = {0};
        struct tg_nvdec_platform_owner o = cold_owner(erista);
        prepare_cold(0);
        m.pmc[0x38/4] |= 1u << 26; m.pmc[0x2c/4] &= ~(1u << 26);
        CHECK(tg_nvdec_platform_init(&io, &p, CHANNEL, SYNCPT, &o) == TG_NVDEC_PLATFORM_OK);
        CHECK(m.toggle_writes == 1 && m.pmc_seq[0] == 25 && m.clamp_writes == 1 && m.ovr_writes == 2);
        CHECK(tg_nvdec_platform_shutdown(&io, &p) == TG_NVDEC_PLATFORM_OK);
        cold_idle_state();
    }
    for (unsigned bad = 0; bad < 3; ++bad) {         /* partial pairs the L4T path would not complete */
        struct tg_nvdec_platform p = {0};
        struct tg_nvdec_platform_owner o = cold_owner(erista);
        prepare_cold(0);
        if (bad == 0) { m.pmc[0x38/4] |= 1u << 25; m.pmc[0x2c/4] &= ~(1u << 25); }   /* NVDEC without NVJPG */
        if (bad == 1) m.pmc[0x38/4] |= 1u << 26;                                       /* NVJPG still clamped */
        if (bad == 2) { m.pmc[0x38/4] |= 1u << 26; m.pmc[0x2c/4] &= ~(1u << 26);
                        m.car[0x2a4/4] &= ~(1u << 3); }                                /* NVJPG not in reset */
        CHECK(tg_nvdec_platform_init(&io, &p, CHANNEL, SYNCPT, &o) != TG_NVDEC_PLATFORM_OK);
        CHECK(!m.writes && !m.acquire_calls && !p.captured);
    }
    {   /* X-bank clocks never come on: SLCG aborts before touching 0x554. */
        struct tg_nvdec_platform p = {0};
        struct tg_nvdec_platform_owner o = cold_owner(erista);
        prepare_cold(0); m.x_enable_fail = true;
        CHECK(tg_nvdec_platform_init(&io, &p, CHANNEL, SYNCPT, &o) == TG_NVDEC_PLATFORM_CLOCK);
        CHECK(!m.ovr_writes && m.toggle_writes == 1 && !p.captured);
        CHECK(m.car[0x298/4] == m.initial_y && m.car[0x280/4] == m.initial_x);
        CHECK((m.car[0x2a4/4] & VIDEO_CLOCK) == VIDEO_CLOCK && !m.acquire_calls);
        CHECK(!m.gate_writes && (m.pmc[0x38/4] & VIDEO_POWER) == (1u << 26));   /* past reset release: stays powered */
    }
    {   /* The override bits stick on: reported, and the register is put back. */
        struct tg_nvdec_platform p = {0};
        struct tg_nvdec_platform_owner o = cold_owner(erista);
        prepare_cold(2); m.ovr_stuck = true;
        CHECK(tg_nvdec_platform_init(&io, &p, CHANNEL, SYNCPT, &o) == TG_NVDEC_PLATFORM_MBIST);
        CHECK(m.ovr_writes >= 2 && m.car[0x554/4] == m.initial_ovr && !p.captured);
        CHECK(m.car[0x298/4] == m.initial_y && m.car[0x280/4] == m.initial_x);
        CHECK((m.car[0x2a4/4] & VIDEO_CLOCK) == VIDEO_CLOCK && !m.acquire_calls);
        CHECK(!m.gate_writes && (m.pmc[0x38/4] & VIDEO_POWER) == (1u << 26));
    }
}
static void test_fresh_ring_readback_failure(void)
{
    const uint32_t dropped[] = {0, CH_BASE+0x14u, CH_BASE+0x20u};
    for (unsigned fail = 0; fail < sizeof(dropped)/sizeof(dropped[0]); ++fail) {
        struct tg_nvdec_platform p = {0};
        uint32_t gather[8] = {0}, push[16] = {0}, expected = 123, observed = 456;
        prepare(); m.push = push; m.push_bytes = sizeof(push);
        m.host[(CH_BASE+0x1c)/4] = 0x00121010u;
        CHECK(start(&p) == TG_NVDEC_PLATFORM_OK);
        m.get_reset_fail = fail == 0;
        m.drop_host_write = dropped[fail];
        CHECK(tg_nvdec_host1x_submit(&io, &p, gather, 5, 0x90000000u,
              push, 0x80000000u, 16u, 2, &expected, &observed) == TG_NVDEC_PLATFORM_SUBMIT);
        CHECK((m.host[(CH_BASE+0x24)/4] & 1u) && !m.host[(CH_BASE+0x18)/4]);
        CHECK(!m.host[SYNC_OFFSET/4] && expected == 123 && observed == 456);
        CHECK(p.active && p.host1x_lease && m.held && !m.release_calls);
        m.get_reset_fail = false; m.drop_host_write = 0;
        m.mc_hang = true;
        CHECK(tg_nvdec_platform_shutdown(&io, &p) == TG_NVDEC_PLATFORM_TIMEOUT);
        CHECK(p.captured && p.host1x_lease && m.held && !m.release_calls);
        m.mc_hang = false;
        CHECK(tg_nvdec_platform_shutdown(&io, &p) == TG_NVDEC_PLATFORM_OK);
        retained_boot_state();
    }
}
static void test_push_address_boundary(void)
{
    struct tg_nvdec_platform p = {0};
    uint32_t gather[8] = {0}, push[16] = {0}, expected = 0, observed = 0;
    prepare(); m.push = push; m.push_bytes = sizeof(push);
    CHECK(start(&p) == TG_NVDEC_PLATFORM_OK);
    unsigned writes = m.writes;
    /* The physical span may end exactly at2^32, but not cross it. END
     * itself is the small relative offset and must not wrap to zero. */
    CHECK(tg_nvdec_host1x_submit(&io, &p, gather, 5, 0x90000000,
          push, 0xffffffe0u, 32, 1, &expected, &observed) == TG_NVDEC_PLATFORM_ARGUMENT);
    CHECK(tg_nvdec_host1x_submit(&io, &p, gather, 5, 0x90000000,
          push, 0, 0xfffffffcu, 1, &expected, &observed) == TG_NVDEC_PLATFORM_ARGUMENT);
    CHECK(m.writes == writes && !expected && !observed);
    CHECK(tg_nvdec_host1x_submit(&io, &p, gather, 5, 0x90000000,
          push, 0xffffffe0u, 28, 1, &expected, &observed) == TG_NVDEC_PLATFORM_OK);
    CHECK(m.host[(CH_BASE+0x14)/4] == 0xffffffe0u && m.host[(CH_BASE+0x20)/4] == 32u);
    CHECK(tg_nvdec_platform_shutdown(&io, &p) == TG_NVDEC_PLATFORM_OK);
    retained_boot_state();
}
static void test_failed_cleanup_retains_ownership(void)
{
    struct tg_nvdec_platform p = {0};
    prepare(); m.acquire_fail = true; m.release_fail = true;
    CHECK(start(&p) == TG_NVDEC_PLATFORM_CLOCK && p.host1x_lease && m.held && !m.writes);
    CHECK(tg_nvdec_platform_shutdown(&io, &p) == TG_NVDEC_PLATFORM_CLOCK && p.captured);
    m.release_fail = false;
    CHECK(tg_nvdec_platform_shutdown(&io, &p) == TG_NVDEC_PLATFORM_OK && !p.captured && !m.held);
    retained_boot_state();

    prepare(); m.source_fail = true;
    CHECK(start(&p) == TG_NVDEC_PLATFORM_CLOCK && p.nvdec_touched && m.held);
    m.source_fail = false;
    CHECK(tg_nvdec_platform_shutdown(&io, &p) == TG_NVDEC_PLATFORM_OK); retained_boot_state();

    for (unsigned fail = 0; fail < 6; ++fail) {
        prepare(); CHECK(start(&p) == TG_NVDEC_PLATFORM_OK);
        if (fail == 0) m.mc_hang = true;
        if (fail == 1) m.mc_pulse = true;
        if (fail == 2) m.reset_fail = true;
        if (fail == 3) m.gate_clear_fail = true;
        if (fail == 4) m.release_fail = true;
        if (fail == 5) { m.get_reset_fail = true; m.host[(CH_BASE+0x1c)/4] = 8; }
        CHECK(tg_nvdec_platform_shutdown(&io, &p) != TG_NVDEC_PLATFORM_OK);
        CHECK(p.captured && p.host1x_lease && m.held);
        CHECK(m.release_calls == (fail == 4 ? 1u : 0u));
        CHECK(!m.pmc_writes && !m.mbist_writes && !m.global_clock_writes);
        m.mc_hang = m.mc_pulse = m.reset_fail = m.gate_clear_fail = m.release_fail = m.get_reset_fail = false;
        CHECK(tg_nvdec_platform_shutdown(&io, &p) == TG_NVDEC_PLATFORM_OK && !m.held);
        retained_boot_state();
    }
}
static void test_direct_route_is_not_assumed(void)
{
    prepare();
    CHECK(tg_nvdec_platform_direct_dma(&io));
    /* T210 ATF enables every client; an unassigned SWGROUP still bypasses.
     * Match the real boot snapshot without pretending CONFIG was readable. */
    m.mc[0x10/4] = m.mc[0x228/4] = m.mc[0x22c/4] = m.mc[0x234/4] = UINT32_MAX;
    CHECK(tg_nvdec_platform_direct_dma(&io));
    const uint32_t offsets[] = {0x250, 0xab4};
    for (unsigned enabled = 0; enabled < 2; ++enabled) {
        m.mc[0x228/4] = m.mc[0x22c/4] = m.mc[0x234/4] = enabled ? UINT32_MAX : 0;
        for (unsigned i = 0; i < sizeof(offsets)/sizeof(offsets[0]); ++i) {
            m.mc[offsets[i]/4] = 0x01020304; /* saved ASIDs, enable clear */
            CHECK(tg_nvdec_platform_direct_dma(&io));
            m.mc[offsets[i]/4] |= 1u << 31;
            CHECK(!tg_nvdec_platform_direct_dma(&io));
            m.mc[offsets[i]/4] = UINT32_MAX;
            CHECK(!tg_nvdec_platform_direct_dma(&io));
            m.mc[offsets[i]/4] = 0;
        }
    }
    /* NVJPG does not execute DMA for H.264. Its dependency is power-only. */
    m.mc[0x234/4] = 3u << 30; m.mc[0xac0/4] = 1u << 31;
    CHECK(tg_nvdec_platform_direct_dma(&io) && !m.writes);
    CHECK(!tg_nvdec_platform_direct_dma(NULL));
}
static void test_clock_admission(void)
{
    /* The actual Windows route needs an enforced floor, not a temporary high
     * EMC voltage. No clock/voltage write is introduced by this admission. */
    CHECK(tg_nvdec_platform_clocks_supported(0x48115408u,0x80000003u,650000u));
    CHECK(tg_nvdec_platform_clocks_supported(0x48115408u,0x80000002u,650000u));
    CHECK(!tg_nvdec_platform_clocks_supported(0x48115408u,0x80000003u,637500u));
    CHECK(!tg_nvdec_platform_clocks_supported(0x48115408u,0x80000001u,1050000u));
    const uint32_t bad_floor[]={0u,600000u,637499u,649999u,1137500u,UINT32_MAX};
    for (unsigned i=0;i<sizeof(bad_floor)/sizeof(bad_floor[0]);++i)
        CHECK(!tg_nvdec_platform_clocks_supported(0x48115408u,0x80000008u,bad_floor[i]));
    CHECK(tg_nvdec_platform_clocks_supported(0x48115408u,0x80000006u,637500u));
    CHECK(tg_nvdec_platform_clocks_supported(0x48115408u,0x80000008u,637500u));
    CHECK(tg_nvdec_platform_clocks_supported(0x48115408u,0x80000003u,1125000u)); /* Erista vdd_core, hekate hw_init.c */
    CHECK(tg_nvdec_platform_clocks_supported(0x48115408u,0xa0000000u,637500u));
    CHECK(!tg_nvdec_platform_clocks_supported(0x48115408u,0x80000005u,637500u));
    CHECK(!tg_nvdec_platform_clocks_supported(0x48115408u,0x80000000u,637500u));
    CHECK(!tg_nvdec_platform_clocks_supported(0x48115408u,0x60000006u,637500u));
    CHECK(!tg_nvdec_platform_clocks_supported(0x48115408u,0xe0000000u,637500u));
    CHECK(!tg_nvdec_platform_clocks_supported(0x48115408u,0x80000106u,637500u));
    CHECK(!tg_nvdec_platform_clocks_supported(UINT32_MAX,0x80000006u,637500u));
    CHECK(!tg_nvdec_platform_clocks_supported(0x48115408u,UINT32_MAX,637500u));
    CHECK(!tg_nvdec_platform_clocks_supported(0x40115408u,0x80000006u,637500u));
    CHECK(!tg_nvdec_platform_clocks_supported(0xc8115408u,0x80000006u,637500u));
    CHECK(tg_nvdec_platform_clocks_supported(0x58005508u,0x80000006u,637500u));
    CHECK(!tg_nvdec_platform_clocks_supported(0x58005408u,0x80000006u,637500u));
    CHECK(!tg_nvdec_platform_clocks_supported(0x58005500u,0x80000006u,637500u));
}
static void test_cold_write_policy(void)
{
    const enum tg_nvdec_aperture PMC = TG_NVDEC_AP_PMC, CAR = TG_NVDEC_AP_CAR;
    const uint32_t ovr = (1u << 9) | (1u << 31);
    CHECK(tg_nvdec_platform_cold_write_allowed(PMC, 0x30, (1u << 8) | 25, 0));
    CHECK(tg_nvdec_platform_cold_write_allowed(PMC, 0x30, (1u << 8) | 26, 0));
    CHECK(tg_nvdec_platform_cold_write_allowed(PMC, 0x34, 1u << 25, 0));
    CHECK(tg_nvdec_platform_cold_write_allowed(PMC, 0x34, 1u << 26, 0));
    /* Any other partition, a missing start bit, combined ids or other PMC words. */
    CHECK(!tg_nvdec_platform_cold_write_allowed(PMC, 0x30, (1u << 8) | 1, 0));  /* TD */
    CHECK(!tg_nvdec_platform_cold_write_allowed(PMC, 0x30, (1u << 8) | 24, 0));
    CHECK(!tg_nvdec_platform_cold_write_allowed(PMC, 0x30, 25, 0));
    CHECK(!tg_nvdec_platform_cold_write_allowed(PMC, 0x34, (1u << 25) | (1u << 26), 0));
    CHECK(!tg_nvdec_platform_cold_write_allowed(PMC, 0x34, 1u << 24, 0));
    CHECK(!tg_nvdec_platform_cold_write_allowed(PMC, 0x34, 0, 0));
    CHECK(!tg_nvdec_platform_cold_write_allowed(PMC, 0x38, 0, 0));
    CHECK(!tg_nvdec_platform_cold_write_allowed(PMC, 0x00, 1, 0));
    /* CAR X set/clear: only mc_capa/mc_cbpa. Y: NVDEC/NVJPG and mc_cdpa/mc_ccpa. */
    CHECK(tg_nvdec_platform_cold_write_allowed(CAR, 0x284, 0x180, 0));
    CHECK(tg_nvdec_platform_cold_write_allowed(CAR, 0x288, 0x080, 0));
    CHECK(!tg_nvdec_platform_cold_write_allowed(CAR, 0x284, 0x181, 0));
    CHECK(!tg_nvdec_platform_cold_write_allowed(CAR, 0x288, 0, 0));
    CHECK(!tg_nvdec_platform_cold_write_allowed(CAR, 0x280, 0x180, 0));         /* raw enable word */
    CHECK(tg_nvdec_platform_cold_write_allowed(CAR, 0x29c, 0x30c, 0));
    CHECK(tg_nvdec_platform_cold_write_allowed(CAR, 0x2a0, 0x300, 0));
    CHECK(!tg_nvdec_platform_cold_write_allowed(CAR, 0x29c, 0x30c | (1u << 4), 0));
    CHECK(!tg_nvdec_platform_cold_write_allowed(CAR, 0x298, 0x4, 0));
    CHECK(tg_nvdec_platform_cold_write_allowed(CAR, 0x2a8, 1u << 2, 0));
    CHECK(tg_nvdec_platform_cold_write_allowed(CAR, 0x2ac, 1u << 3, 0));
    CHECK(!tg_nvdec_platform_cold_write_allowed(CAR, 0x2a8, 0xc, 0));            /* never both at once */
    CHECK(!tg_nvdec_platform_cold_write_allowed(CAR, 0x2ac, 1u << 4, 0));
    CHECK(!tg_nvdec_platform_cold_write_allowed(CAR, 0x2a4, 1u << 2, 0));
    /* 0x554: only bits 9|31 may differ from the value just read. */
    CHECK(tg_nvdec_platform_cold_write_allowed(CAR, 0x554, 0x1234u | ovr, 0x1234u));
    CHECK(tg_nvdec_platform_cold_write_allowed(CAR, 0x554, 0x1234u, 0x1234u | ovr));
    CHECK(!tg_nvdec_platform_cold_write_allowed(CAR, 0x554, 0x1235u | ovr, 0x1234u));
    CHECK(!tg_nvdec_platform_cold_write_allowed(CAR, 0x554, ovr, UINT32_MAX));
    CHECK(!tg_nvdec_platform_cold_write_allowed(CAR, 0x554, UINT32_MAX, UINT32_MAX)); /* failed read-back is not a baseline */
    /* MC 0x970: only the NVDEC (5) / NVJPG (8) bits may change (flush_done clears, gate-back sets). */
    CHECK(tg_nvdec_platform_cold_write_allowed(TG_NVDEC_AP_MC, 0x970, 4, 4 | (1u << 5) | (1u << 8)));
    CHECK(tg_nvdec_platform_cold_write_allowed(TG_NVDEC_AP_MC, 0x970, 4 | (1u << 5), 4 | (1u << 5) | (1u << 8)));
    CHECK(tg_nvdec_platform_cold_write_allowed(TG_NVDEC_AP_MC, 0x970, 4 | (1u << 5) | (1u << 8), 4)); /* gate-back flush */
    CHECK(!tg_nvdec_platform_cold_write_allowed(TG_NVDEC_AP_MC, 0x970, 4 | (1u << 6), 4));          /* foreign bit set */
    CHECK(!tg_nvdec_platform_cold_write_allowed(TG_NVDEC_AP_MC, 0x970, 0, 4 | (1u << 5)));          /* foreign bit 2 */
    CHECK(!tg_nvdec_platform_cold_write_allowed(TG_NVDEC_AP_MC, 0x970, 0, UINT32_MAX));
    CHECK(!tg_nvdec_platform_cold_write_allowed(TG_NVDEC_AP_MC, 0x974, 0, 1u << 5));
    /* Everything else, including every other aperture, stays denied. */
    CHECK(!tg_nvdec_platform_cold_write_allowed(CAR, 0x698, 0x80000002u, 0));
    CHECK(!tg_nvdec_platform_cold_write_allowed(CAR, 0x010, 0, 0));
    CHECK(!tg_nvdec_platform_cold_write_allowed(TG_NVDEC_AP_HOST1X, 0x30, (1u << 8) | 25, 0));
    CHECK(!tg_nvdec_platform_cold_write_allowed(TG_NVDEC_AP_NVDEC, 0x30, (1u << 8) | 25, 0));
}
int main(void)
{
    test_cold_write_policy();
    test_inherited_and_submit();
    test_push_address_boundary();
    test_fresh_ring_readback_failure();
    test_refuse_foreign_or_unknown_state();
    test_erista_cold_power();
    test_failed_cleanup_retains_ownership();
    test_direct_route_is_not_assumed();
    test_clock_admission();
    if (failures) { fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    puts("PASS: B01 inherited power, shared-clock lease, failure retention and Host1x completion (CPU model only)");
    return 0;
}
