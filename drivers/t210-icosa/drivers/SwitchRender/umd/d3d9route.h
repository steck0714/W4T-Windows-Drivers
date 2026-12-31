/* W4T-CREDIT-BEGIN
 * Origin : hayato41200/Windows-for-Switch-Drivers (2026.12.30 sync), Erista (t210/Icosa).
 * Authors: hayato41200 (and their contributors). The upstream file has no author or copyright line.
 * W4T-CREDIT-END */
/* d3d9route.h - see d3d9route.c */
#pragma once
#include <windows.h>
typedef struct D9R_HOST {
    void (*Log)(const char *fmt, ...);
    HMODULE (*LoadDxvk9)(void);   /* loads DXVK's d3d9 once (with its Vulkan driver); NULL = cannot */
    void (*IcdEnv)(BOOL on);      /* around everything that can make DXVK's Vulkan instance */
} D9R_HOST;
/* called from OpenAdapter, caller = its return address */
BOOL D9rInstall(const D9R_HOST *host, void *caller);
