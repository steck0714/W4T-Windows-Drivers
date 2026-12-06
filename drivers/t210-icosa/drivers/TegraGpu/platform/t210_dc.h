/* SPDX-License-Identifier: MIT */
#ifndef TG_GPU_T210_DC_H
#define TG_GPU_T210_DC_H

#include <stdbool.h>
#include <stdint.h>

/* Tegra210 display A word indices. The direct Window A blocks at 0xb80
 * and 0xbc0 avoid changes to the indexed window selector.
 * Register layout: Linux v6.12 drivers/gpu/drm/tegra/{dc.c,dc.h}.
 * The mode constants describe Hekate bdk/display/di{.c,.inl}.
 */
#define T210_DC_COMMAND            0x032
#define T210_DC_INT_STATUS         0x037
#define T210_DC_INT_MASK           0x038
#define T210_DC_INT_ENABLE         0x039
#define T210_DC_STATE_ACCESS       0x040
#define T210_DC_STATE_CONTROL      0x041
#define T210_DC_REG_ACT_CONTROL    0x043
#define T210_DC_OUTPUT_OPTIONS     0x402
#define T210_DC_SYNC_WIDTH         0x407
#define T210_DC_BACK_PORCH         0x408
#define T210_DC_ACTIVE_SIZE        0x409
#define T210_DC_FRONT_PORCH        0x40a
#define T210_DC_DISPLAY_DBG_TIMING 0x4f6u
#define T210_DC_DBG_V_BLANK        (1u << 15)
#define T210_DC_DBG_V_COUNT        0x7fffu
#define T210_DC_WIN_A_OPTIONS      0xb80
#define T210_DC_WIN_A_BYTE_SWAP    0xb81
#define T210_DC_WIN_A_BUFFER       0xb82
#define T210_DC_WIN_A_COLOR        0xb83
#define T210_DC_WIN_A_POSITION     0xb84
#define T210_DC_WIN_A_SIZE         0xb85
#define T210_DC_WIN_A_PRESCALED    0xb86
#define T210_DC_WIN_A_H_INITIAL_DDA 0xb87
#define T210_DC_WIN_A_V_INITIAL_DDA 0xb88
#define T210_DC_WIN_A_DDA          0xb89
#define T210_DC_WIN_A_STRIDE       0xb8a
#define T210_DC_WIN_A_ADDR         0xbc0
#define T210_DC_WIN_A_H_OFFSET     0xbc6
#define T210_DC_WIN_A_V_OFFSET     0xbc8
#define T210_DC_WIN_A_UNDERFLOW    0xbca
#define T210_DC_WIN_A_SURFACE_KIND 0xbcb
#define T210_DC_WIN_A_ADDR_HI      0xbcd

#define T210_DC_MODE_MASK          (3u << 5)
#define T210_DC_MODE_CONTINUOUS    (1u << 5)
#define T210_DC_VBLANK_INT         (1u << 2)
#define T210_DC_READ_ACTIVE        (1u << 0)
#define T210_DC_GENERAL_ACT_REQ    (1u << 0)
#define T210_DC_WIN_A_ACT_REQ      (1u << 1)
#define T210_DC_WIN_A_HCOUNTER     (1u << 2)
#define T210_DC_DSI_ENABLE         (1u << 29)
#define T210_DC_WIN_ENABLE         (1u << 30)
#define T210_DC_WIN_H_DECREMENT    (1u << 0)
#define T210_DC_WIN_V_DECREMENT    (1u << 2)
#define T210_DC_WIN_SCAN_COLUMN    (1u << 4)
#define T210_DC_WIN_TRANSFORM_BITS 0x15u
#define T210_DC_COLOR_BGRA8888     12u
#define T210_DC_PACK(h, v)         ((h) | ((v) << 16))

#define T210_DC_PANEL_WIDTH        720u
#define T210_DC_PANEL_HEIGHT       1280u
#define T210_DC_PANEL_PITCH        (T210_DC_PANEL_WIDTH * 4u)
#define T210_DC_PANEL_ACTIVE       T210_DC_PACK(T210_DC_PANEL_WIDTH, T210_DC_PANEL_HEIGHT)
#define T210_DC_PANEL_SYNC         T210_DC_PACK(72u, 1u)
#define T210_DC_PANEL_BACK         T210_DC_PACK(72u, 9u)
#define T210_DC_PANEL_FRONT        T210_DC_PACK(136u, 10u)
#define T210_DC_PANEL_PRESCALED    T210_DC_PACK(T210_DC_PANEL_PITCH, T210_DC_PANEL_HEIGHT)
#define T210_DC_DDA_IDENTITY       T210_DC_PACK(0x1000u, 0x1000u)

/* Source-to-panel counter-clockwise rotation, independent of mode metadata. */
enum tg_t210_dc_rotation {
    TG_T210_DC_IDENTITY, TG_T210_DC_CCW90, TG_T210_DC_CCW180, TG_T210_DC_CCW270
};

struct tg_t210_dc_layout {
    uint32_t width, height, pitch, options, h_offset, v_offset;
};

bool tg_t210_dc_get_layout(enum tg_t210_dc_rotation rotation, struct tg_t210_dc_layout *layout);

struct tg_t210_dc_scanout {
    uint64_t address;
    bool visible;
    enum tg_t210_dc_rotation rotation;
};

struct tg_t210_dc_io {
    void *context;
    uint32_t (*read32)(void *context, uint32_t word);
    void (*write32)(void *context, uint32_t word, uint32_t value);
};

struct tg_t210_dc {
    struct tg_t210_dc_io io;
    bool owned;
    bool vblank;
    bool boot_hcounter;
    bool boot_visible;
    uint32_t invalid_route_count; /* ISR-serialized invalid MASK/ENABLE samples */
};

enum tg_t210_dc_result {
    TG_T210_DC_OK,
    TG_T210_DC_INVALID,
    TG_T210_DC_BUSY,
    TG_T210_DC_MODE_MISMATCH
};

/* Read the selected register bank without changing the controller. */
bool tg_t210_dc_has_boot_mode(const struct tg_t210_dc_io *io);

/* Zero-initialize state. The caller owns the writable Display A resource
 * and serializes all access, including its interrupt handler. These calls
 * do not sleep. Keep every queued or active scanout allocation pinned.
 */
enum tg_t210_dc_result tg_t210_dc_acquire(struct tg_t210_dc *dc,
    const struct tg_t210_dc_io *io);
void tg_t210_dc_set_vblank(struct tg_t210_dc *dc, bool enabled);
/* Return the W1C bits serviced on this owned controller. Unexpected routed
 * sources lose their IRQ route; masked poll/status latches are preserved. */
uint32_t tg_t210_dc_ack_interrupt(struct tg_t210_dc *dc);
bool tg_t210_dc_ack_vblank(struct tg_t210_dc *dc);
uint64_t tg_t210_dc_active_address(struct tg_t210_dc *dc);
/* Read the active bank only after its pending activation has completed. */
bool tg_t210_dc_latched_scanout(const struct tg_t210_dc *dc, uint64_t *address, bool *visible);
/* Confirm the active address and complete mutable fetch layout together. */
bool tg_t210_dc_latched_surface(const struct tg_t210_dc *dc, struct tg_t210_dc_scanout *scanout);
/* Layout/visibility changes latch at VBlank even for an immediate request.
 * Only an address change with the same fetch layout may use HBlank. */
enum tg_t210_dc_result tg_t210_dc_queue_surface(struct tg_t210_dc *dc,
    const struct tg_t210_dc_scanout *scanout, bool immediate);
/* Error unwind only, under the same display synchronization: replace an
 * outstanding armed fetch with a still-pinned previous binding at VBlank.
 * This is NOT a completion. Confirm the active bank before retiring either
 * binding; on a stuck controller retain the recovery state and backing. */
enum tg_t210_dc_result tg_t210_dc_restore_surface(struct tg_t210_dc *dc,
    const struct tg_t210_dc_scanout *scanout);
/* This fixed-mode path scans a contiguous, page-aligned native surface
 * entirely below 4 GiB. The caller owns its backing and cache visibility.
 */
enum tg_t210_dc_result tg_t210_dc_queue_flip(struct tg_t210_dc *dc, uint64_t address);
/* Change visibility and address in the same native Window A activation. */
enum tg_t210_dc_result tg_t210_dc_queue_scanout(struct tg_t210_dc *dc,
    uint64_t address, bool visible);
/* HBlank is permitted for an address-only change. Visibility changes still
 * latch at VBlank. The caller must confirm the active bank before completing
 * an immediate request. */
enum tg_t210_dc_result tg_t210_dc_queue_immediate(struct tg_t210_dc *dc,
    uint64_t address,bool visible);
/* Queue and confirm the original POST address first. Retry BUSY until
 * the restore activation completes before unmapping or freeing scanout.
 */
enum tg_t210_dc_result tg_t210_dc_release(struct tg_t210_dc *dc);

uint32_t tg_t210_dc_raster_word(const struct tg_t210_dc *dc);

#endif
