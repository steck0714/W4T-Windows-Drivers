/* SPDX-License-Identifier: MIT */
#ifndef TG_GPU_WINDOWS_THERMAL_H
#define TG_GPU_WINDOWS_THERMAL_H
#include <stdint.h>
#include "thermal_policy.h"

typedef struct _TG_GPU_THERMAL {
    uint32_t Level;
    uint32_t Reported;
    uint64_t NextQuery;
} TG_GPU_THERMAL;

VOID TgGpuThermalPace(TG_GPU_THERMAL *Thermal, PKEVENT Stop);
#endif
