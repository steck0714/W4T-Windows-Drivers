/* SPDX-License-Identifier: MIT */
#ifndef TG_SWITCHFAN_BRIGHTNESS_H
#define TG_SWITCHFAN_BRIGHTNESS_H
#include <ntddk.h>
struct _TG_GPU_ADAPTER;

/* Erista (T210, LCD): the backlight is PWM0 and belongs to switchfan.sys. The
 * KMD only asks that owner through \\Device\\SwitchBacklight and never maps the
 * PWM block.
 * All calls are PASSIVE_LEVEL. percent is 0..100. */
BOOLEAN TgGpuSwitchFanBrightnessBoard(const struct _TG_GPU_ADAPTER *);
NTSTATUS TgGpuSwitchFanBrightnessGet(UCHAR *percent);
NTSTATUS TgGpuSwitchFanBrightnessSet(UCHAR percent);
#endif
