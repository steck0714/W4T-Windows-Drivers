/* SPDX-License-Identifier: MIT */
#ifndef TEGRA_GPU_WINDOWS_RESOURCES_H
#define TEGRA_GPU_WINDOWS_RESOURCES_H

#include <ntddk.h>
#include <dispmprt.h>
#include "nvdec_abi.h"
#include "../platform/t210_resources.h"

/* Opt-in, hardware-unverified Erista NVDEC/NVJPG cold power-up (build.py
 * --erista-nvdec-cold-power). Off: PMC and the CAR X bank stay write-denied. */
#ifndef TG_ERISTA_NVDEC_COLD_POWER
#define TG_ERISTA_NVDEC_COLD_POWER 0
#endif

enum tg_nvdec_aperture_resource {
#define NVDEC_APERTURE(name, base, size, writable) TgNvdec##name,
    T210_NVDEC_RESOURCES(NVDEC_APERTURE)
#undef NVDEC_APERTURE
    TgNvdecApertureCount
};
/* CarOvr (CAR 0x554) is needed only by the opt-in cold power-up. An ACPI
 * bundle without it stays fully usable for the inherited-idle path. */
#if TG_ERISTA_NVDEC_COLD_POWER
#define TG_NVDEC_REQUIRED_MASK ((1u << TgNvdecApertureCount) - 1u)
#else
#define TG_NVDEC_REQUIRED_MASK (((1u << TgNvdecApertureCount) - 1u) & ~(1u << TgNvdecCarOvr))
#endif

enum tg_gpu_aperture {
    TgGpuRegisters,
    TgGpuBar1,
    TgGpuAuxRegisters,
    TgGpuCarX,
    TgGpuOut5,
    TgGpuClamp,
    TgGpuMcFlush,
    TgGpuMcAsid,
    TgGpuHidrev,
    TgGpuSpeedo,
    TgGpuCalibration,
    TgGpuApertureCount
};
enum tg_dock_aperture {
#define DOCK_APERTURE(name,base,size,writable) TgDock##name,
    T210_DOCK_RESOURCES(DOCK_APERTURE)
#undef DOCK_APERTURE
    TgDockApertureCount
};

typedef struct _TG_GPU_RESOURCES {
    CM_PARTIAL_RESOURCE_DESCRIPTOR Memory[TgGpuApertureCount];
    CM_PARTIAL_RESOURCE_DESCRIPTOR Interrupt[2]; /* stall, nonstall */
    PVOID Mapping[TgGpuApertureCount];
    /* Optional on the earlier GPU table. Required before enabling nonstall
     * interrupts; supplied by SWITCH_LITE_GPU_IRQ=1, not a raw mapping guess.
     */
    CM_PARTIAL_RESOURCE_DESCRIPTOR Lic;
    PVOID LicMapping;
    CM_PARTIAL_RESOURCE_DESCRIPTOR SpeedoRevision;
    PVOID SpeedoRevisionMapping;
    /* Optional Display A register resource. Startup reads the inherited
     * scanout state. Panel ownership is negotiated separately.
     */
    PVOID DisplayRegisters;
    PVOID DsiRegisters, BoardIdentity;
    BOOLEAN AulaBrightness;
    BOOLEAN PanelAvailable; /* POST range, writable registers and display IRQ. */
    CM_PARTIAL_RESOURCE_DESCRIPTOR DockMemory[TgDockApertureCount];
    PVOID DockMapping[TgDockApertureCount];
    ULONG DockMask,DockOwnedMaps,DockBoard;
    BOOLEAN DockAvailable;
    CM_PARTIAL_RESOURCE_DESCRIPTOR NvdecMemory[TgNvdecApertureCount];
    PVOID NvdecMapping[TgNvdecApertureCount];
    struct tg_nvdec_resource_info NvdecInfo;
    struct tg_nvdec_client_info NvdecClients;
    /* Erista GPU power is reached through the ACPI-declared I2C5 targets,
     * in _CRS order: [0] MAX77621 GPU 0x1C (Exclusive), [1] MAX77620 0x3C
     * (Shared, also owned by the power-button driver for ONOFF polling).
     * The IDs are the Resource Hub connection IDs from the translated list.
     */
    LARGE_INTEGER Connection[2];
    ULONG ConnectionCount;
} TG_GPU_RESOURCES;

/* Adapter start/stop helpers following the render-only WDDM sample's
 * DxgkCbGetDeviceInformation / DxgkCbMapMemory ownership model.
 * Call at PASSIVE_LEVEL with adapter start/stop serialized by the caller.
 * The context must be zero-initialized; release before another acquire.
 * Mapping a resource does not enable its power rail or access its registers.
 */
_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS TgGpuAcquireResources(const DXGKRNL_INTERFACE *Dxgk,
                              TG_GPU_RESOURCES *Resources);
_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS TgGpuReleaseResources(const DXGKRNL_INTERFACE *Dxgk,
                              TG_GPU_RESOURCES *Resources);
/* No physical mapping fallback: returns only a validated assigned slice. */
PULONG TgGpuDockRegister(const TG_GPU_RESOURCES *,ULONG Physical,BOOLEAN Write);

#endif
