/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include "../windows/thermal_policy.h"

int main(void)
{
    assert(tg_gpu_thermal_level(0,74)==0 && tg_gpu_thermal_delay_ms(0)==0);
    assert(tg_gpu_thermal_level(0,75)==1 && tg_gpu_thermal_delay_ms(1)==10);
    assert(tg_gpu_thermal_level(1,71)==1 && tg_gpu_thermal_level(1,70)==0);
    assert(tg_gpu_thermal_level(0,80)==2 && tg_gpu_thermal_level(0,127)==3);
    assert(tg_gpu_thermal_level(3,81)==3 && tg_gpu_thermal_level(3,80)==2);
    assert(tg_gpu_thermal_level(3,0)==0 && tg_gpu_thermal_delay_ms(3)==200);
    puts("GPU thermal pacing policy: PASS");
    return 0;
}
