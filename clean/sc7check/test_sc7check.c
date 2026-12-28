/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <stdio.h>
#include "sc7check.h"

static uint32_t hidrev, scratch1;
static int64_t suspend_feature;
static int smc_calls;
static uint32_t rd(void *c, uint32_t a) { if (a == 0x70000804u) return hidrev; assert(a == 0x7000e454u); return scratch1; }
static int64_t smc(void *c, uint32_t fid, uint64_t x1, uint64_t x2)
{
    smc_calls++;
    /* read only: never anything that changes a power state */
    assert(fid == 0x84000000u || fid == 0x8400000au || fid == 0xc4000004u);
    return (fid == 0x8400000au && x1 == 0xc400000eu) ? suspend_feature : 0;
}
static void lg(void *c, const char *m, uint64_t v) {}

int main(void)
{
    sc7_io io = { rd, smc, lg, 0 };
    hidrev = 0x2127; assert(sc7_check(&io) == SC7_WRONG_SOC && smc_calls == 0);
    hidrev = 0x2116; suspend_feature = -1; scratch1 = 0xffe10000u; assert(sc7_check(&io) == SC7_NOT_OFFERED);
    suspend_feature = 0; scratch1 = 0; assert(sc7_check(&io) == SC7_NO_EXIT_ADDRESS);
    scratch1 = 0xffe10000u; assert(sc7_check(&io) == SC7_READY);
    scratch1 = 0xff710000u; assert(sc7_check(&io) == SC7_READY);
    puts("sc7check: all passed");
    return 0;
}
