/* SPDX-License-Identifier: MIT
 *
 * T210 / T210B01 inherited NVDEC power, clock, reset and Host1x submission.
 *
 * Register contract:
 *  - PMC NVDEC/NVJPG ids 25/26, CLAMP_STATUS 0x2c, PWRGATE_TOGGLE 0x30,
 *    PWRGATE_STATUS 0x38. This path only reads these inherited states.
 *  - CAR CLK_OUT_ENB_Y 0x298 bit 2, CLK_SOURCE_NVDEC 0x698 mux PLLP (value
 *    4 in mux_pllc2_c_c3_pllp_plla1_clkm), RST_DEV_Y_SET/CLR 0x2a8/0x2ac.
 *    Linux v6.8 drivers/clk/tegra/{clk.h,clk-tegra-periph.c}.
 *  - T210 Host1x05: channel registers at 0x4000*channel, sync registers at
 *    0x2100, SYNCPT(id) at 0x2100+0xf80+4*id.  Linux drivers/gpu/host1x.
 * Noble powergate-t21x.c skips the SLCG/MBIST workaround on T210B01 and
 * retains a reference for already-powered partitions, including NVJPG.
 *
 * Optional Erista cold power-up (owner->allow_erista_cold_power, off by
 * default, never run for T210B01): follows CTCaer/switch-l4t-kernel-4.9
 * drivers/platform/tegra/powergate/powergate-t21x.c __tegra1xx_unpowergate().
 *  - PMC REMOVE_CLAMPING 0x34. Partition order NVJPG, then NVDEC
 *    (tegra210_pg_nvdec_unpowergate). Order per partition: toggle, partition clock,
 *    reset assert, clamp removal, reset release, MC flush_done (hot-reset bit
 *    5 NVDEC / 8 NVJPG of MC 0x970), SLCG workaround, clocks off.
 *  - SLCG workaround: clocks mc_capa/mc_cbpa (CAR X bits 7/8), mc_cdpa/mc_ccpa
 *    (CAR Y bits 8/9) and the sibling video clock are enabled, CAR 0x554
 *    LVL2_CLK_GATE_OVRE bits 9|31 are set, then both are undone. Clock bank
 *    and bit positions come from clk-tegra-periph.c ids 167/168/200/201/194/195
 *    and clk.c bank offsets (X 0x280.., Y 0x298..). No handle_lvl2_ovr hook
 *    exists for NVDEC/NVJPG in that file.
 *  - Deviations: only clocks this sequence turned on are turned off again
 *    (the L4T clk framework refcounts; raw SET/CLR here must not gate a clock
 *    another owner enabled), CAR 0x554 bits are restored to their prior value,
 *    and NVDEC's MC hot-reset bit is cleared by flush_done as in L4T, then set
 *    and cleared again by the existing NVDEC init below. The pair ends power-on, unclamped, reset
 *    asserted and clock-gated: exactly the inherited-idle state.
 * Failure unwinding follows L4T err_clk_on/err_clamp: power-gate the partition
 * again (MC flush, PMC toggle). L4T does not unwind later steps, nor do we.
 * Not verified on hardware.
 */
#include "t210_nvdec.h"

#include <string.h>

#define PMC_PWRGATE_TOGGLE    0x30u
#define PMC_CLAMP_STATUS      0x2cu
#define PMC_PWRGATE_STATUS    0x38u
#define PMC_TOGGLE_START      (1u << 8)
#define PMC_NVDEC             25u
#define PMC_NVJPG             26u
#define PMC_VIDEO_BITS        ((1u << PMC_NVDEC) | (1u << PMC_NVJPG))

#define CAR_CLK_OUT_ENB_Y     0x298u
#define CAR_CLK_OUT_ENB_Y_SET 0x29cu
#define CAR_CLK_OUT_ENB_Y_CLR 0x2a0u
#define CAR_RST_DEV_Y_SET     0x2a8u
#define CAR_RST_DEV_Y_CLR     0x2acu
#define CAR_RST_DEV_Y         0x2a4u
#define CAR_CLK_SOURCE_NVDEC  0x698u
#define CAR_NVDEC_BIT         (1u << 2)
#define CAR_NVJPG_BIT         (1u << 3)
#define CAR_NVDEC_MUX_PLLP    (4u << 29)
#define CAR_NVDEC_SOURCE      (CAR_NVDEC_MUX_PLLP | 2u) /* U7.1:408MHz ->204MHz */
#define CAR_NVDEC_MUX_MASK    0xe00000ffu

#define PMC_REMOVE_CLAMPING   0x34u
#define CAR_CLK_OUT_ENB_X     0x280u
#define CAR_CLK_OUT_ENB_X_SET 0x284u
#define CAR_CLK_OUT_ENB_X_CLR 0x288u
#define CAR_LVL2_CLK_GATE_OVRE 0x554u
#define CAR_VIDEO_LVL2_OVR    ((1u << 9) | (1u << 31))
#define CAR_SLCG_X            ((1u << 7) | (1u << 8))  /* mc_capa, mc_cbpa */
#define CAR_SLCG_Y            ((1u << 8) | (1u << 9))  /* mc_cdpa, mc_ccpa */

#define HOST1X_CHANNEL_STRIDE 0x4000u
#define HOST1X_SYNC_BASE      0x2100u
#define HOST1X_SYNCPT_BASE    (HOST1X_SYNC_BASE + 0xf80u)
#define HOST1X_CMDPROC_STOP   (HOST1X_SYNC_BASE + 0xacu)
#define HOST1X_CH_TEARDOWN    (HOST1X_SYNC_BASE + 0xb0u)
#define HOST1X_CFEMPTY        (1u << 11)
#define MC_FLUSH             0x970u
#define MC_FLUSH_STATUS      0x974u
#define MC_NVDEC_BIT         (1u << 5)
#define MC_NVJPG_BIT         (1u << 8)   /* same MC_CLIENT_HOTRESET_CTRL word, mainline tegra210.c */
#define HOST1X_CHANNEL_DMASTART 0x14u
#define HOST1X_CHANNEL_DMAPUT   0x18u
#define HOST1X_CHANNEL_DMAGET   0x1cu
#define HOST1X_CHANNEL_DMAEND   0x20u
#define HOST1X_CHANNEL_DMACTRL  0x24u
#define HOST1X_CHANNEL_CHANNELCTRL 0x98u
#define HOST1X_DMACTRL_STOP     1u
#define HOST1X_DMACTRL_GETRST   2u
#define HOST1X_DMACTRL_INITGET  4u
#define HOST1X_CHANNELCTRL_FILTER (1u << 2)
#define HOST1X_PUSH_RESTART     0x50000000u
#define HOST1X_PUSH_NOP         0x20000000u

#define HOST1X_CLASS_NVDEC 0xf0u
#define HOST1X_OP_SETCLASS(class, offset, mask) \
    (((0u) << 28) | ((offset) << 16) | ((class) << 6) | (mask))
#define HOST1X_OP_GATHER(count) ((6u << 28) | (count))

static uint32_t r32(const struct tg_nvdec_platform_io *io,
                    enum tg_nvdec_aperture ap, uint32_t offset)
{
    return io->read32(io->ctx, ap, offset);
}

static void w32(const struct tg_nvdec_platform_io *io, enum tg_nvdec_aperture ap,
                uint32_t offset, uint32_t value)
{
    io->write32(io->ctx, ap, offset, value);
    (void)r32(io, ap, offset);   /* posting read for CAR/PMC ordering */
}

static bool poll_bit(const struct tg_nvdec_platform_io *io,
                     enum tg_nvdec_aperture ap, uint32_t offset,
                     uint32_t mask, bool set, uint32_t timeout_ms)
{
    uint32_t elapsed = 0;
    const uint32_t step = 10;

    for (;;) {
        const uint32_t value = r32(io, ap, offset);
        if (value == UINT32_MAX)
            return false;
        if (((value & mask) != 0) == set)
            return true;
        if (elapsed >= timeout_ms * 1000u)
            return false;
        io->delay_us(io->ctx, step);
        elapsed += step;
    }
}

/* Wait until (register & mask) == want. */
static bool poll_mask(const struct tg_nvdec_platform_io *io,
                      enum tg_nvdec_aperture ap, uint32_t offset,
                      uint32_t mask, uint32_t want, uint32_t timeout_ms)
{
    uint32_t elapsed = 0;

    for (;;) {
        const uint32_t value = r32(io, ap, offset);
        if (value == UINT32_MAX)
            return false;
        if ((value & mask) == want)
            return true;
        if (elapsed >= timeout_ms * 1000u)
            return false;
        io->delay_us(io->ctx, 10);
        elapsed += 10;
    }
}

static uint32_t channel_base(const struct tg_nvdec_platform *p)
{
    return p->channel * HOST1X_CHANNEL_STRIDE;
}

static void channel_stop(const struct tg_nvdec_platform_io *io,
                         const struct tg_nvdec_platform *p)
{
    if (p->channel >= 12)
        return;
    w32(io, TG_NVDEC_AP_HOST1X, channel_base(p) + HOST1X_CHANNEL_DMACTRL,
        HOST1X_DMACTRL_STOP);
}

void tg_nvdec_platform_zero(struct tg_nvdec_platform *p)
{
    if (p)
        memset(p, 0, sizeof(*p));
}

static bool valid_io(const struct tg_nvdec_platform_io *io)
{
    return io && io->read32 && io->write32 && io->delay_us;
}

bool tg_nvdec_platform_direct_dma(const struct tg_nvdec_platform_io *io)
{
    uint32_t hc, dec;
    if (!io || !io->read32) return false;
    hc = r32(io, TG_NVDEC_AP_MC, 0x250u);
    dec = r32(io, TG_NVDEC_AP_MC, 0xab4u);
    if (hc == UINT32_MAX || dec == UINT32_MAX) return false;
    /* A clear SWGROUP ASID_ENABLE leaves the client in bypass regardless
     * of the per-client translation-enable words. T210 ATF initializes
     * those words to all ones; they are not an MMIO failure sentinel.
     * Noble's __smmu_client_set_hwgrp_default() disables a group through
     * its ASID register alone. Never change an existing address space.
     * NVJPG performs no DMA in this path; its clock/reset stay inactive. */
    return !((hc | dec) & (1u << 31));
}

bool tg_nvdec_platform_clocks_supported(uint32_t pllp, uint32_t source,
                                      uint32_t core_boot_floor_uv)
{
    const uint32_t enabled_locked = (1u << 30) | (1u << 27);
    if (core_boot_floor_uv < 637500u || core_boot_floor_uv > 1125000u ||
        core_boot_floor_uv % 12500u || pllp == UINT32_MAX || source == UINT32_MAX ||
        (pllp & (enabled_locked | (1u << 31))) != enabled_locked ||
        (source & ~0xe00000ffu)) return false;
    /* PLLP without OVERRIDE uses its fixed hardware rate. With OVERRIDE,
     * OUT0 is the VCO; DIVP applies to OUT2, not this parent. */
    if (pllp & (1u << 28)) {
        const uint32_t m = pllp & 31u, n = (pllp >> 8) & 1023u;
        if (!m || 38400u * n != 408000u * m) return false;
    }
    switch (source >> 29) {
    /* T210 selects tegra_clk_host1x_9, whose sparse mux table maps PLLP to4
     * and CLK_M to5. Value3 is PLLC4_OUT2, outside this owner's contract. */
    case 4:
        /* Normal B01 process0 admits204MHz at650mV; SLT process0 at625mV.
         * Use their intersection, rather than the temporary EMC voltage.
         * DIV=3 observed on Windows is163.2MHz; keep that inherited rate. */
        return (source & 255u) >= (core_boot_floor_uv >= 650000u ? 2u : 6u);
    case 5: return true; /* CLK_M <=38.4MHz, even before its local divider */
    default: return false; /* no ownership claim over another PLL */
    }
}

/* The caller serializes this shared MC word against graphics reset/power
 * transitions. Only NVDEC's client bit may change. */
static bool set_mc_flush(const struct tg_nvdec_platform_io *io, bool set)
{
    uint32_t value = r32(io, TG_NVDEC_AP_MC, MC_FLUSH);
    if (value == UINT32_MAX)
        return false;
    value = (value & ~MC_NVDEC_BIT) | (set ? MC_NVDEC_BIT : 0);
    w32(io, TG_NVDEC_AP_MC, MC_FLUSH, value);
    value = r32(io, TG_NVDEC_AP_MC, MC_FLUSH);
    return value != UINT32_MAX && !!(value & MC_NVDEC_BIT) == set;
}

static bool wait_mc_drained(const struct tg_nvdec_platform_io *io)
{
    uint32_t consecutive = 0;
    /* Require stable acknowledgement, following the existing GPU MC drain
     * policy. A single transient assertion cannot retire DMA backing. */
    for (uint32_t us = 0; us <= 100000u; us += 10u) {
        const uint32_t value = r32(io, TG_NVDEC_AP_MC, MC_FLUSH_STATUS);
        if (value == UINT32_MAX)
            return false;
        consecutive = value & MC_NVDEC_BIT ? consecutive + 1u : 0u;
        if (consecutive == 5u)
            return true;
        io->delay_us(io->ctx, 10);
    }
    return false;
}

/* CAR X/Y clock gates this cold sequence itself turned on. Only these are
 * ever turned off again; a gate another owner already had on is left alone. */
/* L4T clk.c / clk-periph-gate.c follow every CAR enable, reset set/clear and
 * LVL2 override write with a read-back and fence_udelay(2). */
static void car_w32(const struct tg_nvdec_platform_io *io, uint32_t offset,
                    uint32_t value)
{
    w32(io, TG_NVDEC_AP_CAR, offset, value);
    io->delay_us(io->ctx, 2);
}

struct cold_clocks {
    uint32_t x, y;
};

static bool cold_clocks_on(const struct tg_nvdec_platform_io *io,
                           struct cold_clocks *c, uint32_t x, uint32_t y)
{
    const uint32_t cx = r32(io, TG_NVDEC_AP_CAR, CAR_CLK_OUT_ENB_X);
    const uint32_t cy = r32(io, TG_NVDEC_AP_CAR, CAR_CLK_OUT_ENB_Y);
    uint32_t nx, ny;

    if (cx == UINT32_MAX || cy == UINT32_MAX)
        return false;
    nx = x & ~cx;
    ny = y & ~cy;
    c->x |= nx;   /* recorded before the write so cleanup covers a failed enable */
    c->y |= ny;
    if (nx)
        car_w32(io, CAR_CLK_OUT_ENB_X_SET, nx);
    if (ny)
        car_w32(io, CAR_CLK_OUT_ENB_Y_SET, ny);
    return poll_mask(io, TG_NVDEC_AP_CAR, CAR_CLK_OUT_ENB_X, nx, nx, 100) &&
           poll_mask(io, TG_NVDEC_AP_CAR, CAR_CLK_OUT_ENB_Y, ny, ny, 100);
}

static bool cold_clocks_off(const struct tg_nvdec_platform_io *io,
                            struct cold_clocks *c, uint32_t x, uint32_t y)
{
    const uint32_t nx = x & c->x, ny = y & c->y;

    c->x &= ~nx;
    c->y &= ~ny;
    if (nx)
        car_w32(io, CAR_CLK_OUT_ENB_X_CLR, nx);
    if (ny)
        car_w32(io, CAR_CLK_OUT_ENB_Y_CLR, ny);
    return poll_mask(io, TG_NVDEC_AP_CAR, CAR_CLK_OUT_ENB_X, nx, 0, 100) &&
           poll_mask(io, TG_NVDEC_AP_CAR, CAR_CLK_OUT_ENB_Y, ny, 0, 100);
}

/* T210 SLCG/MBIST workaround for one freshly ungated partition. The caller's
 * partition clock `own` stays on; the extra gates and the CAR override bits
 * are returned to their previous state before this returns, even on error. */
static enum tg_nvdec_platform_result cold_slcg(
    const struct tg_nvdec_platform_io *io, struct cold_clocks *c,
    uint32_t own, uint32_t sibling)
{
    enum tg_nvdec_platform_result r = TG_NVDEC_PLATFORM_OK;
    uint32_t ovr, value;

    if (!cold_clocks_on(io, c, CAR_SLCG_X, CAR_SLCG_Y | sibling))
        return TG_NVDEC_PLATFORM_CLOCK;
    ovr = r32(io, TG_NVDEC_AP_CAR, CAR_LVL2_CLK_GATE_OVRE);
    if (ovr == UINT32_MAX)
        return TG_NVDEC_PLATFORM_MBIST;
    car_w32(io, CAR_LVL2_CLK_GATE_OVRE, ovr | CAR_VIDEO_LVL2_OVR);
    value = r32(io, TG_NVDEC_AP_CAR, CAR_LVL2_CLK_GATE_OVRE);
    if (value == UINT32_MAX || (value & CAR_VIDEO_LVL2_OVR) != CAR_VIDEO_LVL2_OVR)
        r = TG_NVDEC_PLATFORM_MBIST;
    /* L4T order: drop the SLCG clocks first, then clear the override. */
    if (!cold_clocks_off(io, c, c->x, c->y & ~own) && r == TG_NVDEC_PLATFORM_OK)
        r = TG_NVDEC_PLATFORM_CLOCK;
    value = r32(io, TG_NVDEC_AP_CAR, CAR_LVL2_CLK_GATE_OVRE);
    if (value == UINT32_MAX) {
        if (r == TG_NVDEC_PLATFORM_OK)
            r = TG_NVDEC_PLATFORM_MBIST;
    } else {
        car_w32(io, CAR_LVL2_CLK_GATE_OVRE,
            (value & ~CAR_VIDEO_LVL2_OVR) | (ovr & CAR_VIDEO_LVL2_OVR));
        value = r32(io, TG_NVDEC_AP_CAR, CAR_LVL2_CLK_GATE_OVRE);
        if ((value & CAR_VIDEO_LVL2_OVR) != (ovr & CAR_VIDEO_LVL2_OVR) &&
            r == TG_NVDEC_PLATFORM_OK)
            r = TG_NVDEC_PLATFORM_MBIST;
    }
    return r;
}

/* L4T tegra210_pg_mc_flush_done(): after reset release and before the SLCG
 * step the partition's MC hot-reset bit is cleared (mainline: unblock DMA =
 * control &= ~bit). Only that one bit is cleared, and only if it is set. */
static bool cold_mc_flush_done(const struct tg_nvdec_platform_io *io, uint32_t bit)
{
    uint32_t value = r32(io, TG_NVDEC_AP_MC, MC_FLUSH);

    if (value == UINT32_MAX)
        return false;
    if (!(value & bit))
        return true;
    w32(io, TG_NVDEC_AP_MC, MC_FLUSH, value & ~bit);
    value = r32(io, TG_NVDEC_AP_MC, MC_FLUSH);
    return value != UINT32_MAX && !(value & bit);
}

/* L4T powergate_module(): tegra210_pg_mc_flush() (hot-reset bit set, wait for
 * the MC to acknowledge) and then the PMC toggle back to gated. If the MC does
 * not acknowledge, the bit is restored and the partition stays powered. */
static bool cold_gate_back(const struct tg_nvdec_platform_io *io,
                           uint32_t pmc_id, uint32_t mc_bit)
{
    const uint32_t pmc_bit = 1u << pmc_id;
    const uint32_t before = r32(io, TG_NVDEC_AP_MC, MC_FLUSH);

    if (before == UINT32_MAX)
        return false;
    w32(io, TG_NVDEC_AP_MC, MC_FLUSH, before | mc_bit);
    if (!poll_mask(io, TG_NVDEC_AP_MC, MC_FLUSH_STATUS, mc_bit, mc_bit, 100)) {
        w32(io, TG_NVDEC_AP_MC, MC_FLUSH, before);
        return false;
    }
    w32(io, TG_NVDEC_AP_PMC, PMC_PWRGATE_TOGGLE, PMC_TOGGLE_START | pmc_id);
    return poll_mask(io, TG_NVDEC_AP_PMC, PMC_PWRGATE_TOGGLE, PMC_TOGGLE_START, 0, 10) &&
           poll_mask(io, TG_NVDEC_AP_PMC, PMC_PWRGATE_STATUS, pmc_bit, 0, 10);
}

/* One partition, L4T __tegra1xx_unpowergate() order. Like L4T, a failure while
 * enabling the partition clock or removing the clamp (reset asserted) unwinds
 * by power-gating the partition again (cold_gate_back). Later failures leave
 * it powered; clocks this sequence enabled are released and reset re-asserted. */
static enum tg_nvdec_platform_result cold_partition(
    const struct tg_nvdec_platform_io *io, uint32_t pmc_id,
    uint32_t own, uint32_t sibling)
{
    const uint32_t pmc_bit = 1u << pmc_id;
    struct cold_clocks c = {0, 0};
    const uint32_t mc_bit = pmc_id == PMC_NVDEC ? MC_NVDEC_BIT : MC_NVJPG_BIT;
    bool reset_released = false, gate_back = false;
    enum tg_nvdec_platform_result r = TG_NVDEC_PLATFORM_POWER;

    w32(io, TG_NVDEC_AP_PMC, PMC_PWRGATE_TOGGLE, PMC_TOGGLE_START | pmc_id);
    if (!poll_mask(io, TG_NVDEC_AP_PMC, PMC_PWRGATE_TOGGLE, PMC_TOGGLE_START, 0, 10) ||
        !poll_mask(io, TG_NVDEC_AP_PMC, PMC_PWRGATE_STATUS, pmc_bit, pmc_bit, 10))
        return TG_NVDEC_PLATFORM_POWER;
    io->delay_us(io->ctx, 10);
    gate_back = true;   /* L4T err_clk_on */

    r = TG_NVDEC_PLATFORM_CLOCK;
    if (!cold_clocks_on(io, &c, 0, own))
        goto fail;
    r = TG_NVDEC_PLATFORM_RESET;
    gate_back = false;  /* reset state unknown until the assert is verified */
    car_w32(io, CAR_RST_DEV_Y_SET, own);
    if (!poll_mask(io, TG_NVDEC_AP_CAR, CAR_RST_DEV_Y, own, own, 100))
        goto fail;
    gate_back = true;   /* L4T err_clamp: reset asserted, clock still on */
    io->delay_us(io->ctx, 10);

    r = TG_NVDEC_PLATFORM_POWER;
    w32(io, TG_NVDEC_AP_PMC, PMC_REMOVE_CLAMPING, pmc_bit);
    if (!poll_mask(io, TG_NVDEC_AP_PMC, PMC_CLAMP_STATUS, pmc_bit, 0, 10))
        goto fail;
    io->delay_us(io->ctx, 10);

    r = TG_NVDEC_PLATFORM_RESET;
    reset_released = true;   /* set first: a failed release must be re-asserted */
    gate_back = false;       /* L4T does not unwind past this point */
    car_w32(io, CAR_RST_DEV_Y_CLR, own);
    if (!poll_mask(io, TG_NVDEC_AP_CAR, CAR_RST_DEV_Y, own, 0, 100))
        goto fail;
    io->delay_us(io->ctx, 10);

    r = TG_NVDEC_PLATFORM_RESET;
    if (!cold_mc_flush_done(io, mc_bit))
        goto fail;
    io->delay_us(io->ctx, 10);

    r = cold_slcg(io, &c, own, sibling);
    if (r != TG_NVDEC_PLATFORM_OK)
        goto fail;

    r = TG_NVDEC_PLATFORM_CLOCK;
    if (!cold_clocks_off(io, &c, c.x, c.y))
        goto fail;
    /* Back to the inherited-idle contract: reset asserted, clock gated. */
    r = TG_NVDEC_PLATFORM_RESET;
    car_w32(io, CAR_RST_DEV_Y_SET, own);
    if (!poll_mask(io, TG_NVDEC_AP_CAR, CAR_RST_DEV_Y, own, own, 100))
        goto fail;
    return TG_NVDEC_PLATFORM_OK;

fail:
    {
        const bool clocks_off = cold_clocks_off(io, &c, c.x, c.y);
        if (reset_released)
            car_w32(io, CAR_RST_DEV_Y_SET, own);
        if (gate_back && clocks_off)
            (void)cold_gate_back(io, pmc_id, mc_bit);
    }
    return r;
}

/* L4T tegra210_pg_nvdec_unpowergate(): NVJPG's partition first, then NVDEC
 * (NVDEC depends on NVJPG). Like L4T, a partition that is already powered is
 * skipped. An NVJPG-only pair is completed only if NVJPG is unclamped and in
 * reset; NVDEC powered without NVJPG, a busy PMC toggle or any live video
 * clock is refused without a single write. */
static enum tg_nvdec_platform_result erista_cold_power_up(
    const struct tg_nvdec_platform_io *io)
{
    const uint32_t video_clocks = CAR_NVDEC_BIT | CAR_NVJPG_BIT;
    const uint32_t power = r32(io, TG_NVDEC_AP_PMC, PMC_PWRGATE_STATUS);
    const uint32_t toggle = r32(io, TG_NVDEC_AP_PMC, PMC_PWRGATE_TOGGLE);
    const uint32_t gate = r32(io, TG_NVDEC_AP_CAR, CAR_CLK_OUT_ENB_Y);
    enum tg_nvdec_platform_result r;

    if (power == UINT32_MAX || toggle == UINT32_MAX)
        return TG_NVDEC_PLATFORM_POWER;
    if (gate == UINT32_MAX)
        return TG_NVDEC_PLATFORM_ARGUMENT;
    if ((power & PMC_VIDEO_BITS) == PMC_VIDEO_BITS)
        return TG_NVDEC_PLATFORM_OK;
    if ((toggle & PMC_TOGGLE_START) || (power & (1u << PMC_NVDEC)))
        return TG_NVDEC_PLATFORM_POWER;
    if (gate & video_clocks)
        return TG_NVDEC_PLATFORM_OWNERSHIP;
    if (power & (1u << PMC_NVJPG)) {
        const uint32_t clamp = r32(io, TG_NVDEC_AP_PMC, PMC_CLAMP_STATUS);
        const uint32_t reset = r32(io, TG_NVDEC_AP_CAR, CAR_RST_DEV_Y);

        if (clamp == UINT32_MAX || (clamp & (1u << PMC_NVJPG)))
            return TG_NVDEC_PLATFORM_POWER;
        if (reset == UINT32_MAX || !(reset & CAR_NVJPG_BIT))
            return TG_NVDEC_PLATFORM_OWNERSHIP;
    } else {
        r = cold_partition(io, PMC_NVJPG, CAR_NVJPG_BIT, CAR_NVDEC_BIT);
        if (r != TG_NVDEC_PLATFORM_OK)
            return r;
    }
    return cold_partition(io, PMC_NVDEC, CAR_NVDEC_BIT, CAR_NVJPG_BIT);
}

bool tg_nvdec_platform_cold_write_allowed(enum tg_nvdec_aperture ap,
                                          uint32_t offset, uint32_t value,
                                          uint32_t old)
{
    const uint32_t y_clocks = CAR_NVDEC_BIT | CAR_NVJPG_BIT | CAR_SLCG_Y;

    if (ap == TG_NVDEC_AP_PMC) {
        if (offset == PMC_PWRGATE_TOGGLE)
            return value == (PMC_TOGGLE_START | PMC_NVDEC) ||
                   value == (PMC_TOGGLE_START | PMC_NVJPG);
        if (offset == PMC_REMOVE_CLAMPING)
            return value == (1u << PMC_NVDEC) || value == (1u << PMC_NVJPG);
        return false;
    }
    if (ap == TG_NVDEC_AP_MC) {
        /* flush_done clears, gate-back sets: only NVDEC (5) / NVJPG (8) may change. */
        return offset == MC_FLUSH && old != UINT32_MAX &&
               !((old ^ value) & ~(MC_NVDEC_BIT | MC_NVJPG_BIT));
    }
    if (ap != TG_NVDEC_AP_CAR)
        return false;
    switch (offset) {
    case CAR_CLK_OUT_ENB_X_SET:
    case CAR_CLK_OUT_ENB_X_CLR:
        return value != 0 && !(value & ~CAR_SLCG_X);
    case CAR_CLK_OUT_ENB_Y_SET:
    case CAR_CLK_OUT_ENB_Y_CLR:
        return value != 0 && !(value & ~y_clocks);
    case CAR_RST_DEV_Y_SET:
    case CAR_RST_DEV_Y_CLR:
        return value == CAR_NVDEC_BIT || value == CAR_NVJPG_BIT;
    case CAR_LVL2_CLK_GATE_OVRE:
        return old != UINT32_MAX && !((old ^ value) & ~CAR_VIDEO_LVL2_OVR);
    default:
        return false;
    }
}

enum tg_nvdec_platform_result tg_nvdec_platform_init(
    const struct tg_nvdec_platform_io *io, struct tg_nvdec_platform *p,
    uint32_t channel, uint32_t syncpt,
    const struct tg_nvdec_platform_owner *owner)
{
    uint32_t power, clamp, toggle, gate, reset, source, flush, value, ctrl;
    const uint32_t video_clocks = CAR_NVDEC_BIT | CAR_NVJPG_BIT;

    if (!valid_io(io) || !p || !owner || !owner->acquire_host1x ||
        !owner->release_host1x || channel >= 12 || syncpt >= 192)
        return TG_NVDEC_PLATFORM_ARGUMENT;
    if (p->captured || p->host1x_lease || p->nvdec_touched)
        return TG_NVDEC_PLATFORM_OWNERSHIP;
    /* T210 (0x2110) and T210B01 (0x2120) share the Host1x05/NVDEC layout.
     * Both are admitted only through the same inherited-idle checks below. */
    if ((owner->hidrev & 0xfff0u) != 0x2120u && (owner->hidrev & 0xfff0u) != 0x2110u)
        return TG_NVDEC_PLATFORM_UNSUPPORTED;
    if ((owner->pllp_base & ((1u << 31) | (1u << 30) | (1u << 27))) !=
        ((1u << 30) | (1u << 27)))
        return TG_NVDEC_PLATFORM_CLOCK;
    if (owner->allow_erista_cold_power) {
        enum tg_nvdec_platform_result cold;
        if ((owner->hidrev & 0xfff0u) != 0x2110u)
            return TG_NVDEC_PLATFORM_UNSUPPORTED;
        cold = erista_cold_power_up(io);
        if (cold != TG_NVDEC_PLATFORM_OK)
            return cold;
    }

    /* Already powered is not evidence of a foreign owner. Admit only a
     * powered, unclamped, reset and clock-gated firmware handoff, with both
     * NVDEC and its NVJPG dependency retained. Other states require their
     * actual owner; do not toggle PMC or force resets to manufacture them. */
    power = r32(io, TG_NVDEC_AP_PMC, PMC_PWRGATE_STATUS);
    clamp = r32(io, TG_NVDEC_AP_PMC, PMC_CLAMP_STATUS);
    toggle = r32(io, TG_NVDEC_AP_PMC, PMC_PWRGATE_TOGGLE);
    if (power == UINT32_MAX || clamp == UINT32_MAX || toggle == UINT32_MAX ||
        (power & PMC_VIDEO_BITS) != PMC_VIDEO_BITS ||
        (clamp & PMC_VIDEO_BITS) || (toggle & PMC_TOGGLE_START))
        return TG_NVDEC_PLATFORM_POWER;
    gate = r32(io, TG_NVDEC_AP_CAR, CAR_CLK_OUT_ENB_Y);
    reset = r32(io, TG_NVDEC_AP_CAR, CAR_RST_DEV_Y);
    source = r32(io, TG_NVDEC_AP_CAR, CAR_CLK_SOURCE_NVDEC);
    flush = r32(io, TG_NVDEC_AP_MC, MC_FLUSH);
    if (gate == UINT32_MAX || reset == UINT32_MAX || source == UINT32_MAX ||
        flush == UINT32_MAX)
        return TG_NVDEC_PLATFORM_ARGUMENT;
    if ((gate & video_clocks) || (reset & video_clocks) != video_clocks)
        return TG_NVDEC_PLATFORM_OWNERSHIP;

    p->owner = *owner;
    p->channel = channel;
    p->syncpt = syncpt;
    p->saved_pmc_status = power;
    p->saved_clamp_status = clamp;
    p->saved_gate_y = gate;
    p->saved_reset_y = reset;
    p->saved_source = source;
    p->saved_mc_flush = flush;
    p->captured = true;
    /* A failed provider request can have taken a reference. Its idempotent
     * release must finish before we discard the callback/context. */
    p->host1x_lease = true;
    if (!owner->acquire_host1x(owner->ctx))
        return TG_NVDEC_PLATFORM_CLOCK;
    p->host1x_clock = true;

    value = r32(io, TG_NVDEC_AP_HOST1X, channel_base(p));
    ctrl = r32(io, TG_NVDEC_AP_HOST1X, channel_base(p) + HOST1X_CHANNEL_DMACTRL);
    /* The caller has exclusively reserved a fresh software channel; the
     * video engines above are still reset/gated. Require stopped DMA and an
     * empty FIFO, not equality of inherited pointers to an unknown old ring.
     * First submit programs and verifies our ring before starting DMA. This
     * admission never retires a previous submission or signals completion. */
    if (value == UINT32_MAX || ctrl == UINT32_MAX ||
        !(value & HOST1X_CFEMPTY) || (ctrl & 7u) != HOST1X_DMACTRL_STOP)
        return TG_NVDEC_PLATFORM_OWNERSHIP;
    channel_stop(io, p);
    p->channel_started = true;

    /* Reset was asserted by the handoff and remains asserted while changing
     * the local source/gate. Host1x reset and CAR L are never programmed here. */
    p->nvdec_touched = true;
    w32(io, TG_NVDEC_AP_CAR, CAR_CLK_SOURCE_NVDEC,
        (source & ~CAR_NVDEC_MUX_MASK) | CAR_NVDEC_SOURCE);
    value = r32(io, TG_NVDEC_AP_CAR, CAR_CLK_SOURCE_NVDEC);
    if (value == UINT32_MAX || (value & CAR_NVDEC_MUX_MASK) != CAR_NVDEC_SOURCE)
        return TG_NVDEC_PLATFORM_CLOCK;
    w32(io, TG_NVDEC_AP_CAR, CAR_CLK_OUT_ENB_Y_SET, CAR_NVDEC_BIT);
    p->nvdec_clock = true;
    if (!poll_bit(io, TG_NVDEC_AP_CAR, CAR_CLK_OUT_ENB_Y, CAR_NVDEC_BIT, true, 100))
        return TG_NVDEC_PLATFORM_CLOCK;
    io->delay_us(io->ctx, 10);
    if (!set_mc_flush(io, false))
        return TG_NVDEC_PLATFORM_RESET;
    w32(io, TG_NVDEC_AP_CAR, CAR_RST_DEV_Y_CLR, CAR_NVDEC_BIT);
    if (!poll_bit(io, TG_NVDEC_AP_CAR, CAR_RST_DEV_Y, CAR_NVDEC_BIT, false, 100))
        return TG_NVDEC_PLATFORM_RESET;
    io->delay_us(io->ctx, 10);
    /* T210B01 has no T210 SLCG/MBIST workaround. NVJPG is only a retained
     * power dependency here, not an engine whose reset/clock we may change. */
    p->active = true;
    return TG_NVDEC_PLATFORM_OK;
}

enum tg_nvdec_platform_result tg_nvdec_platform_shutdown(
    const struct tg_nvdec_platform_io *io, struct tg_nvdec_platform *p)
{
    enum tg_nvdec_platform_result result;
    uint32_t value;
    if (!valid_io(io) || !p)
        return TG_NVDEC_PLATFORM_ARGUMENT;
    if (p->nvdec_touched) {
        result = tg_nvdec_platform_quiesce(io, p);
        if (result != TG_NVDEC_PLATFORM_OK)
            return result;
        w32(io, TG_NVDEC_AP_CAR, CAR_CLK_OUT_ENB_Y_CLR, CAR_NVDEC_BIT);
        if (!poll_bit(io, TG_NVDEC_AP_CAR, CAR_CLK_OUT_ENB_Y, CAR_NVDEC_BIT, false, 100))
            return TG_NVDEC_PLATFORM_CLOCK;
        p->nvdec_clock = false;
        w32(io, TG_NVDEC_AP_CAR, CAR_CLK_SOURCE_NVDEC, p->saved_source);
        value = r32(io, TG_NVDEC_AP_CAR, CAR_CLK_SOURCE_NVDEC);
        if (value == UINT32_MAX ||
            (value & CAR_NVDEC_MUX_MASK) != (p->saved_source & CAR_NVDEC_MUX_MASK))
            return TG_NVDEC_PLATFORM_CLOCK;
        if (!set_mc_flush(io, (p->saved_mc_flush & MC_NVDEC_BIT) != 0))
            return TG_NVDEC_PLATFORM_RESET;
        /* Reset remains asserted, matching the admitted initial state.
         * Never turn off either inherited partition or restore whole banks. */
        p->nvdec_touched = false;
        p->active = false;
    }
    if (p->channel_started) {
        /* A timed-out ring can leave GET behind PUT even after teardown.
         * With DMA stopped and quiescence proved, clear its backing addresses
         * and initialize GET from the empty PUT before releasing the lease.
         * This is channel retirement, not a submission or syncpoint signal. */
        if (!p->quiesced || !p->host1x_clock)
            return TG_NVDEC_PLATFORM_OWNERSHIP;
        channel_stop(io, p);
        w32(io, TG_NVDEC_AP_HOST1X, channel_base(p) + HOST1X_CHANNEL_DMAPUT, 0);
        w32(io, TG_NVDEC_AP_HOST1X, channel_base(p) + HOST1X_CHANNEL_DMASTART, 0);
        w32(io, TG_NVDEC_AP_HOST1X, channel_base(p) + HOST1X_CHANNEL_DMAEND, 0);
        w32(io, TG_NVDEC_AP_HOST1X, channel_base(p) + HOST1X_CHANNEL_DMACTRL,
            HOST1X_DMACTRL_STOP | HOST1X_DMACTRL_GETRST | HOST1X_DMACTRL_INITGET);
        w32(io, TG_NVDEC_AP_HOST1X, channel_base(p) + HOST1X_CHANNEL_DMACTRL,
            HOST1X_DMACTRL_STOP);
        value = r32(io, TG_NVDEC_AP_HOST1X, channel_base(p) + HOST1X_CHANNEL_DMACTRL);
        if (value == UINT32_MAX || !(value & HOST1X_DMACTRL_STOP) ||
            r32(io, TG_NVDEC_AP_HOST1X, channel_base(p) + HOST1X_CHANNEL_DMAPUT) != 0 ||
            r32(io, TG_NVDEC_AP_HOST1X, channel_base(p) + HOST1X_CHANNEL_DMAGET) != 0)
            return TG_NVDEC_PLATFORM_SUBMIT;
        p->channel_started = false;
    }
    if (p->host1x_lease) {
        if (!p->owner.release_host1x || !p->owner.release_host1x(p->owner.ctx))
            return TG_NVDEC_PLATFORM_CLOCK;
        p->host1x_lease = false;
    }
    tg_nvdec_platform_zero(p);
    return TG_NVDEC_PLATFORM_OK;
}

enum tg_nvdec_platform_result tg_nvdec_host1x_stop(
    const struct tg_nvdec_platform_io *io, struct tg_nvdec_platform *p)
{
    return tg_nvdec_platform_quiesce(io, p);
}

enum tg_nvdec_platform_result tg_nvdec_platform_quiesce(
    const struct tg_nvdec_platform_io *io, struct tg_nvdec_platform *p)
{
    uint32_t stop;
    if (!valid_io(io) || !p || p->channel >= 12)
        return TG_NVDEC_PLATFORM_ARGUMENT;
    if (!p->nvdec_touched || p->quiesced)
        return TG_NVDEC_PLATFORM_OK;
    if (p->channel_started) {
        stop = r32(io, TG_NVDEC_AP_HOST1X, HOST1X_CMDPROC_STOP);
        if (stop == UINT32_MAX)
            return TG_NVDEC_PLATFORM_SUBMIT;
        w32(io, TG_NVDEC_AP_HOST1X, HOST1X_CMDPROC_STOP, stop | (1u << p->channel));
        channel_stop(io, p);
        w32(io, TG_NVDEC_AP_HOST1X, HOST1X_CH_TEARDOWN, 1u << p->channel);
    }
    w32(io, TG_NVDEC_AP_CAR, CAR_RST_DEV_Y_SET, CAR_NVDEC_BIT);
    if (!poll_bit(io, TG_NVDEC_AP_CAR, CAR_RST_DEV_Y, CAR_NVDEC_BIT, true, 100))
        return TG_NVDEC_PLATFORM_RESET;
    if (!set_mc_flush(io, true))
        return TG_NVDEC_PLATFORM_RESET;
    if (!wait_mc_drained(io) ||
        (p->channel_started &&
         !poll_bit(io, TG_NVDEC_AP_HOST1X, channel_base(p), HOST1X_CFEMPTY, true, 100)))
        return TG_NVDEC_PLATFORM_TIMEOUT;
    /* No syncpoint is advanced here. Reset/drain establishes memory safety,
     * while the failed decode remains failed. */
    p->quiesced = true;
    return TG_NVDEC_PLATFORM_OK;
}

enum tg_nvdec_platform_result tg_nvdec_host1x_submit(
    const struct tg_nvdec_platform_io *io, struct tg_nvdec_platform *p,
    const uint32_t *gather, uint32_t words, uint64_t gather_bus,
    void *push, uint64_t push_bus, uint32_t push_size,
    uint32_t timeout_ms, uint32_t *expected, uint32_t *observed)
{
    uint32_t *pb = push;
    uint32_t base, value;
    uint32_t elapsed = 0;
    const uint32_t step = 10;

    if (!valid_io(io) || !p || !gather || !words || words > 0xffffu || !push ||
        push_size < 16u || (push_size & 3u) || (gather_bus & 3u) ||
        (push_bus & 15u) || (gather_bus >> 32) || (push_bus >> 32) ||
        (uint64_t)words * 4u > UINT64_C(0x100000000) - gather_bus ||
        (uint64_t)push_size + 4u > UINT32_MAX ||
        (uint64_t)push_size + 4u > UINT64_C(0x100000000) - push_bus ||
        !expected || !observed)
        return TG_NVDEC_PLATFORM_ARGUMENT;
    if (!p->active || !p->host1x_clock || !p->nvdec_clock || p->quiesced ||
        p->channel >= 12 || p->syncpt >= 192 || !timeout_ms || timeout_ms > 5000u)
        return TG_NVDEC_PLATFORM_ARGUMENT;

    base = channel_base(p);
    channel_stop(io, p);

    /* This encoder currently uses only low32-bit gather/push addresses. */
    pb[0] = HOST1X_OP_SETCLASS(HOST1X_CLASS_NVDEC, 0, 0);
    pb[1] = HOST1X_OP_GATHER(words);
    pb[2] = (uint32_t)gather_bus;
    /* A RESTART here would jump back into the published gather repeatedly.
     * The ring wrap instruction belongs only beyond its usable capacity. */
    pb[3] = HOST1X_PUSH_NOP;
    ((uint32_t *)((uint8_t *)push + push_size))[0] = HOST1X_PUSH_RESTART;

    value = r32(io, TG_NVDEC_AP_HOST1X, base + HOST1X_CHANNEL_CHANNELCTRL);
    w32(io, TG_NVDEC_AP_HOST1X, base + HOST1X_CHANNEL_CHANNELCTRL,
        value | HOST1X_CHANNELCTRL_FILTER);

    w32(io, TG_NVDEC_AP_HOST1X, base + HOST1X_CHANNEL_DMASTART,
        (uint32_t)push_bus);
    w32(io, TG_NVDEC_AP_HOST1X, base + HOST1X_CHANNEL_DMAPUT, 0);
    /* DMAEND is relative to DMASTART, including the wrap word. The old
     * upstream absolute-address interpretation was corrected by Linux
     * 0e43b8da154a95f4369da4068a43ad9d700f4cea; it could permit prefetch
     * beyond the mapped push buffer. */
    w32(io, TG_NVDEC_AP_HOST1X, base + HOST1X_CHANNEL_DMAEND,
        push_size + 4u);
    w32(io, TG_NVDEC_AP_HOST1X, base + HOST1X_CHANNEL_DMACTRL,
        HOST1X_DMACTRL_STOP | HOST1X_DMACTRL_GETRST | HOST1X_DMACTRL_INITGET);
    value = r32(io, TG_NVDEC_AP_HOST1X, base + HOST1X_CHANNEL_DMACTRL);
    if (value == UINT32_MAX || !(value & HOST1X_DMACTRL_STOP) ||
        r32(io, TG_NVDEC_AP_HOST1X, base + HOST1X_CHANNEL_DMASTART) != (uint32_t)push_bus ||
        r32(io, TG_NVDEC_AP_HOST1X, base + HOST1X_CHANNEL_DMAEND) != push_size + 4u ||
        r32(io, TG_NVDEC_AP_HOST1X, base + HOST1X_CHANNEL_DMAPUT) != 0 ||
        r32(io, TG_NVDEC_AP_HOST1X, base + HOST1X_CHANNEL_DMAGET) != 0)
        return TG_NVDEC_PLATFORM_SUBMIT;
    value = r32(io, TG_NVDEC_AP_HOST1X, HOST1X_CMDPROC_STOP);
    if (value == UINT32_MAX)
        return TG_NVDEC_PLATFORM_SUBMIT;
    w32(io, TG_NVDEC_AP_HOST1X, HOST1X_CMDPROC_STOP, value & ~(1u << p->channel));
    w32(io, TG_NVDEC_AP_HOST1X, base + HOST1X_CHANNEL_DMACTRL, 0);
    *expected = r32(io, TG_NVDEC_AP_HOST1X,
                    HOST1X_SYNCPT_BASE + 4u * p->syncpt) + 1u;
    w32(io, TG_NVDEC_AP_HOST1X, base + HOST1X_CHANNEL_DMAPUT, 16u);

    for (;;) {
        value = r32(io, TG_NVDEC_AP_HOST1X,
                    HOST1X_SYNCPT_BASE + 4u * p->syncpt);
        if ((int32_t)(value - *expected) >= 0)
            break;
        if (elapsed >= timeout_ms * 1000u) {
            channel_stop(io, p);
            *observed = value;
            return TG_NVDEC_PLATFORM_TIMEOUT;
        }
        io->delay_us(io->ctx, step);
        elapsed += step;
    }
    channel_stop(io, p);
    *observed = value;
    return TG_NVDEC_PLATFORM_OK;
}
