/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef SC7CHECK_H
#define SC7CHECK_H
#include <stdint.h>

typedef struct {
    uint32_t (*read32)(void *ctx, uint32_t addr);
    int64_t (*smc)(void *ctx, uint32_t fid, uint64_t x1, uint64_t x2);
    void (*log)(void *ctx, const char *msg, uint64_t value);
    void *ctx;
} sc7_io;

typedef enum { SC7_READY, SC7_NOT_OFFERED, SC7_NO_EXIT_ADDRESS, SC7_WRONG_SOC } sc7_result;

sc7_result sc7_check(const sc7_io *io);
const char *sc7_result_name(sc7_result r);
#endif
