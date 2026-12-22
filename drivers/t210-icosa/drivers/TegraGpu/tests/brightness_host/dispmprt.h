/* SPDX-License-Identifier: MIT
 * Host stand-in for the display port types the brightness interface uses. */
#ifndef TG_TEST_DISPMPRT_H
#define TG_TEST_DISPMPRT_H
#include <ntddk.h>
typedef struct { PVOID Unused; } *PINTERFACE;
typedef struct {
    const GUID *InterfaceType;
    ULONG Size, Version;
    PINTERFACE Interface;
    ULONG DeviceUid;
} *PQUERY_INTERFACE, QUERY_INTERFACE;
typedef struct {
    ULONG Size, Version;
    PVOID Context;
    VOID (*InterfaceReference)(PVOID);
    VOID (*InterfaceDereference)(PVOID);
    NTSTATUS (*GetPossibleBrightness)(PVOID, ULONG, PUCHAR, PUCHAR);
    NTSTATUS (*SetBrightness)(PVOID, UCHAR);
    NTSTATUS (*GetBrightness)(PVOID, PUCHAR);
} DXGK_BRIGHTNESS_INTERFACE;
#define DXGK_BRIGHTNESS_INTERFACE_VERSION_1 1
#define DISPLAY_ADAPTER_HW_ID 0xffffffffu
#endif
