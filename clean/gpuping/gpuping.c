/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * See gpuping.h. Register addresses and provenance: ../PROVENANCE-ja.md */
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

#define RAIL            0x1c          /* MAX77621 feeding the GPU */
#define RAIL_VOUT       0x00          /* bit7 = enable, bits6:0 = 606.25 mV + 6.25 mV * code */
#define RAIL_ID1        0x04
#define PMIC            0x3c          /* MAX77620 */
#define PMIC_GPIO6      0x3c          /* rail EN pin */
#define PMIC_AME        0x40
#define GPIO_OUT_HIGH   0x09          /* push-pull, output, drive 1 */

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

static int check(const gp_io *io, uint32_t addr, uint32_t mask, uint32_t want)
{
    US(2);
    return (RD(addr) & mask) == want ? 0 : -1;
}

gp_result gp_run(const gp_io *io, int go, uint32_t *boot0)
{
    uint8_t id, vout, gpio, ame;
    uint32_t clk0, pllp0, v;
    gp_result r = GP_WRITE_FAILED;
    int bad = 0, stage = 0;

    *boot0 = 0;
    v = RD(HIDREV);
    SAY("HIDREV", v);
    if ((v & 0xfff0u) != 0x2110u) return GP_WRONG_SOC;
    if (!(RD(RST_X) & GPU_RST) || !(RD(GPU_RG_CNTRL) & 1u)) return GP_NOT_IDLE;
    if (!(RD(CLK_ENB_H) & (1u << 15))) return GP_CLOCK_OFF;
    if (io->i2c_read(io->ctx, RAIL, RAIL_ID1, &id) || io->i2c_read(io->ctx, RAIL, RAIL_VOUT, &vout) ||
        io->i2c_read(io->ctx, PMIC, PMIC_GPIO6, &gpio) || io->i2c_read(io->ctx, PMIC, PMIC_AME, &ame))
        return GP_PMIC_MISMATCH;
    SAY("rail ID1", id);
    SAY("rail VOUT", vout);
    SAY("GPIO6", gpio);
    SAY("AME_GPIO", ame);
    /* Only continue if the rail is off, set to 0.95..1.00 V, and its enable pin is a plain GPIO not driving high.
     * We never change the voltage code. */
    if (id != 0x12 || (vout & 0x80) || (vout & 0x7f) < 0x37 || (vout & 0x7f) > 0x3f ||
        (ame & (1u << 6)) || (!(gpio & 0x02) && (gpio & 0x08)))
        return GP_PMIC_MISMATCH;
    if (!go) return GP_CHECKS_PASSED;

    clk0 = RD(CLK_ENB_X);
    pllp0 = RD(PLLP_OUT5);
    SAY("saved CLK_ENB_X", clk0);
    SAY("saved PLLP_OUT5", pllp0);

    SAY("step 1: rail enable bit", vout | 0x80u);
    stage = 1;
    if (i2c_set(io, RAIL, RAIL_VOUT, (uint8_t)(vout | 0x80))) goto undo;
    SAY("step 2: GPIO6 high", GPIO_OUT_HIGH);
    stage = 2;
    if (i2c_set(io, PMIC, PMIC_GPIO6, GPIO_OUT_HIGH)) goto undo;
    US(2000);
    SAY("step 3: PLLP_OUT5 204 MHz", PLLP_OUT5_204M);
    stage = 3;
    WR(PLLP_OUT5, PLLP_OUT5_204M);
    if (check(io, PLLP_OUT5, 0xffff0000u & PLLP_OUT5_204M, PLLP_OUT5_204M)) goto undo;
    SAY("step 4: GPU clocks on", GPU_BITS);
    stage = 4;
    WR(CLK_ENB_X_SET, GPU_BITS);
    if (check(io, CLK_ENB_X, GPU_BITS, GPU_BITS)) goto undo;
    US(10);
    SAY("step 5: remove clamp", 0);
    stage = 5;
    WR(GPU_RG_CNTRL, 0);
    if (check(io, GPU_RG_CNTRL, 1, 0)) goto undo;
    US(10);
    SAY("step 6: release GPU reset", GPU_RST);
    stage = 6;
    WR(RST_X_CLR, GPU_RST);
    if (check(io, RST_X, GPU_RST, 0)) goto undo;
    US(100);
    SAY("step 7: read BOOT_0 (a hang here means the GPU did not answer)", GPU_BOOT_0);
    *boot0 = RD(GPU_BOOT_0);
    SAY("BOOT_0", *boot0);
    r = (*boot0 == 0 || *boot0 == 0xffffffffu) ? GP_NO_ANSWER : GP_OK;

undo:
    /* Reverse order. Keep going after a failure: every step that can be undone must be tried. */
    SAY("restore from stage", (uint32_t)stage);
    if (stage >= 6) { WR(RST_X_SET, GPU_RST); bad |= check(io, RST_X, GPU_RST, GPU_RST); US(10); }
    if (stage >= 5) { WR(GPU_RG_CNTRL, 1); bad |= check(io, GPU_RG_CNTRL, 1, 1); US(10); }
    if (stage >= 4) {
        v = GPU_BITS & ~clk0;               /* only the clocks that were off before */
        if (v) WR(CLK_ENB_X_CLR, v);
        bad |= check(io, CLK_ENB_X, GPU_BITS, clk0 & GPU_BITS);
    }
    if (stage >= 3) { WR(PLLP_OUT5, pllp0); bad |= check(io, PLLP_OUT5, 0xffffffffu, pllp0); }
    if (stage >= 2) bad |= i2c_set(io, PMIC, PMIC_GPIO6, gpio);
    if (stage >= 1) bad |= i2c_set(io, RAIL, RAIL_VOUT, vout);
    return bad ? GP_RESTORE_FAILED : r;
}

const char *gp_result_name(gp_result r)
{
    static const char *const n[] = { "OK", "CHECKS_PASSED (dry run)", "WRONG_SOC", "GPU_NOT_IDLE", "I2C5_CLOCK_OFF",
                                     "PMIC_MISMATCH", "WRITE_FAILED", "NO_ANSWER", "RESTORE_FAILED (power off now)" };
    return (unsigned)r < sizeof(n) / sizeof(n[0]) ? n[r] : "?";
}
