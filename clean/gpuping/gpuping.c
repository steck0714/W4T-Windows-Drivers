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

gp_result gp_run(const gp_io *io, int go, uint32_t *boot0)
{
    uint8_t id, vout, dvs, ctrl1, ctrl2, gpio, ame;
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
    /* Only continue if the rail is off, both voltage slots are 0.95..1.00 V, and its enable pin is a plain GPIO
     * not driving high. We never change the voltage codes. */
    if (id != 0x12 || (vout & 0x80) || !rail_code_ok(vout) || !rail_code_ok(dvs) ||
        (ame & (1u << 6)) || (!(gpio & 0x02) && (gpio & 0x08)))
        return GP_PMIC_MISMATCH;
    if (!go) return GP_CHECKS_PASSED;

    clk0 = RD(CLK_ENB_X);
    pllp0 = RD(PLLP_OUT5);
    SAY("saved CLK_ENB_X", clk0);
    SAY("saved PLLP_OUT5", pllp0);

    SAY("step 1: rail CONTROL1/2", ((uint32_t)RAIL_CTRL1_RUN << 8) | RAIL_CTRL2_RUN);
    stage = 1;
    if (i2c_set(io, RAIL, RAIL_CTRL1, RAIL_CTRL1_RUN) || i2c_set(io, RAIL, RAIL_CTRL2, RAIL_CTRL2_RUN)) goto undo;
    SAY("step 2: rail enable bit", vout | 0x80u);
    stage = 2;
    if (i2c_set(io, RAIL, RAIL_VOUT, (uint8_t)(vout | 0x80))) goto undo;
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
    if (stage >= 2) bad |= i2c_set(io, RAIL, RAIL_VOUT, vout);
    if (stage >= 1) {
        bad |= i2c_set(io, RAIL, RAIL_CTRL1, ctrl1);
        bad |= i2c_set(io, RAIL, RAIL_CTRL2, ctrl2);
    }
    return bad ? GP_RESTORE_FAILED : r;
}

const char *gp_result_name(gp_result r)
{
    static const char *const n[] = { "OK", "CHECKS_PASSED (dry run)", "WRONG_SOC", "GPU_NOT_IDLE", "I2C5_CLOCK_OFF",
                                     "PMIC_MISMATCH", "WRITE_FAILED", "NO_ANSWER", "RESTORE_FAILED (power off now)" };
    return (unsigned)r < sizeof(n) / sizeof(n[0]) ? n[r] : "?";
}
