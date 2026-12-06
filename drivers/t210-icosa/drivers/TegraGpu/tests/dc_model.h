/* SPDX-License-Identifier: MIT
 * Explicit assembly/armed/active register banks for display controls.
 * DC_CHECK is supplied by the host or Windows test harness.
 */
#ifndef TG_TEST_DC_MODEL_H
#define TG_TEST_DC_MODEL_H
#include "../platform/t210_dc.h"
#include "../platform/t210_resources.h"

struct display_model {
    uint32_t assembly[T210_GPU_DC_SIZE / 4];
    uint32_t armed[T210_GPU_DC_SIZE / 4];
    uint32_t active[T210_GPU_DC_SIZE / 4];
    uint32_t update;
    unsigned reads, writes;
};

static uint32_t read_reg(void *context, uint32_t word)
{
    struct display_model *m = context;
    ++m->reads;
    DC_CHECK(word < T210_GPU_DC_SIZE / 4);
    if ((m->assembly[T210_DC_STATE_ACCESS] & T210_DC_READ_ACTIVE) &&
        word >= 0xb80 && word <= 0xbcd)
        return m->active[word];
    return m->assembly[word];
}

static void write_reg(void *context, uint32_t word, uint32_t value)
{
    struct display_model *m = context;
    ++m->writes;
    switch (word) {
    case T210_DC_STATE_CONTROL:
        if (value & 0x300u) {
            DC_CHECK(!(value & ~0x300u));
            m->update = value >> 8;
            memcpy(m->armed, m->assembly, sizeof(m->armed));
        } else {
            DC_CHECK(value && value == m->update);
            m->assembly[word] |= value;
            m->update = 0;
        }
        return;
    case T210_DC_INT_STATUS:
        DC_CHECK(value && !(value & ~(m->assembly[word] | T210_DC_VBLANK_INT)));
        m->assembly[word] &= ~value;
        return;
    case T210_DC_STATE_ACCESS: case T210_DC_REG_ACT_CONTROL:
    case T210_DC_INT_MASK: case T210_DC_INT_ENABLE:
    case T210_DC_WIN_A_OPTIONS: case T210_DC_WIN_A_STRIDE:
    case T210_DC_WIN_A_H_OFFSET: case T210_DC_WIN_A_V_OFFSET:
    case T210_DC_WIN_A_ADDR:
        m->assembly[word] = value;
        return;
    default:
        /* Rotation must not change the inherited DSI timing or pixel format. */
        DC_CHECK(!"unexpected display register write");
    }
}

static void latch(struct display_model *m, bool vblank)
{
    if ((vblank || (m->assembly[T210_DC_REG_ACT_CONTROL] & T210_DC_WIN_A_HCOUNTER)) &&
        (m->assembly[T210_DC_STATE_CONTROL] & T210_DC_WIN_A_ACT_REQ)) {
        memcpy(&m->active[0xb80], &m->armed[0xb80], (0xbce - 0xb80) * sizeof(uint32_t));
        m->assembly[T210_DC_STATE_CONTROL] &= ~T210_DC_WIN_A_ACT_REQ;
    }
    if (vblank) m->assembly[T210_DC_STATE_CONTROL] = 0;
}

static void initialize(struct display_model *m)
{
    memset(m, 0, sizeof(*m));
    uint32_t *r = m->assembly;
    r[T210_DC_COMMAND] = T210_DC_MODE_CONTINUOUS;
    r[T210_DC_OUTPUT_OPTIONS] = T210_DC_DSI_ENABLE;
    r[T210_DC_ACTIVE_SIZE] = T210_DC_PANEL_ACTIVE;
    r[T210_DC_SYNC_WIDTH] = T210_DC_PANEL_SYNC;
    r[T210_DC_BACK_PORCH] = T210_DC_PANEL_BACK;
    r[T210_DC_FRONT_PORCH] = T210_DC_PANEL_FRONT;
    r[T210_DC_WIN_A_OPTIONS] = T210_DC_WIN_ENABLE;
    r[T210_DC_WIN_A_COLOR] = T210_DC_COLOR_BGRA8888;
    r[T210_DC_WIN_A_SIZE] = T210_DC_PANEL_ACTIVE;
    r[T210_DC_WIN_A_PRESCALED] = T210_DC_PANEL_PRESCALED;
    r[T210_DC_WIN_A_DDA] = T210_DC_DDA_IDENTITY;
    r[T210_DC_WIN_A_STRIDE] = 720 * 4;
    r[T210_DC_WIN_A_ADDR] = T210_GPU_POST_FB_BASE;
    r[T210_DC_REG_ACT_CONTROL] = 0x454;
    memcpy(m->active, r, sizeof(m->active));
}

#endif
