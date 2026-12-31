/* SPDX-License-Identifier: MIT */
#ifndef TG_GPU_THERMAL_POLICY_H
#define TG_GPU_THERMAL_POLICY_H
#include <stdint.h>

#define TG_GPU_THERMAL_LEVELS 3u
#define TG_GPU_THERMAL_HYSTERESIS_C 5u

static inline uint32_t tg_gpu_thermal_enter_c(uint32_t level)
{
    return level==1u?75u:level==2u?80u:85u;
}
static inline uint32_t tg_gpu_thermal_delay_ms(uint32_t level)
{
    return level==0u?0u:level==1u?10u:level==2u?50u:200u;
}
static inline uint32_t tg_gpu_thermal_level(uint32_t level,uint32_t temp_c)
{
    while(level<TG_GPU_THERMAL_LEVELS && temp_c>=tg_gpu_thermal_enter_c(level+1u))++level;
    while(level && temp_c+TG_GPU_THERMAL_HYSTERESIS_C<=tg_gpu_thermal_enter_c(level))--level;
    return level;
}
#endif
