/* SPDX-License-Identifier: MIT */
/* Erista LCD brightness: the Windows brightness interface forwarded to
 * switchfan.sys (see switchfan_brightness.h). */
#include "adapter.h"
#include "dispatch_wait.h"
#include "switchfan_brightness.h"

static NTSTATUS lock(TG_GPU_ADAPTER *a){return TgGpuWaitForGate(&a->Brightness.Gate,NULL);}
static void unlock(TG_GPU_ADAPTER *a){(VOID)KeReleaseMutex(&a->Brightness.Gate,FALSE);}

/* Gate held. */
static NTSTATUS probe(TG_GPU_ADAPTER *a)
{
    UCHAR current=0;
    NTSTATUS status=TgGpuSwitchFanBrightnessGet(&current);
    a->Brightness.Available=NT_SUCCESS(status)?TRUE:FALSE;
    return status;
}

NTSTATUS TgGpuBrightnessStart(TG_GPU_ADAPTER *a)
{
    PAGED_CODE();
    if(!a)return STATUS_INVALID_PARAMETER;
    if(!TgGpuSwitchFanBrightnessBoard(a))return STATUS_SUCCESS;
    NTSTATUS status=lock(a);if(!NT_SUCCESS(status))return status;
    // A new start ends a previous stop, so a later query can probe again.
    a->Brightness.Stopping=FALSE;
    status=probe(a);
    unlock(a);return status;
}

/* switchfan keeps the user's level: nothing to restore. */
NTSTATUS TgGpuBrightnessStop(TG_GPU_ADAPTER *a)
{
    PAGED_CODE();
    if(!a)return STATUS_INVALID_PARAMETER;
    NTSTATUS status=lock(a);if(!NT_SUCCESS(status))return status;
    a->Brightness.Stopping=TRUE;a->Brightness.Available=FALSE;
    unlock(a);return STATUS_SUCCESS;
}

/* switchfan follows the console display state (off/dimmed) by itself. */
NTSTATUS TgGpuBrightnessPower(TG_GPU_ADAPTER *a,BOOLEAN active)
{
    PAGED_CODE();
    UNREFERENCED_PARAMETER(active);
    return a?STATUS_SUCCESS:STATUS_INVALID_PARAMETER;
}

static VOID reference(PVOID context){TG_GPU_ADAPTER*a=context;InterlockedIncrement(&a->Brightness.References);}
static VOID dereference(PVOID context){TG_GPU_ADAPTER*a=context;InterlockedDecrement(&a->Brightness.References);}
static NTSTATUS possible(PVOID context,ULONG size,PUCHAR count,PUCHAR levels)
{
    TG_GPU_ADAPTER *a=context;
    PAGED_CODE();
    if(!a||!count)return STATUS_INVALID_PARAMETER;
    if(size<101){*count=101;return STATUS_BUFFER_TOO_SMALL;}
    if(!levels)return STATUS_INVALID_PARAMETER;
    NTSTATUS status=lock(a);if(!NT_SUCCESS(status))return status;
    if(!a->Brightness.Available||a->Brightness.Stopping)status=STATUS_DEVICE_NOT_READY;
    else {for(UINT i=0;i<=100;++i)levels[i]=(UCHAR)i;*count=101;}
    unlock(a);return status;
}
static NTSTATUS get(PVOID context,PUCHAR value)
{
    TG_GPU_ADAPTER *a=context;
    PAGED_CODE();
    if(!a||!value)return STATUS_INVALID_PARAMETER;
    NTSTATUS status=lock(a);if(!NT_SUCCESS(status))return status;
    status=(!a->Brightness.Available||a->Brightness.Stopping)?STATUS_DEVICE_NOT_READY:
        TgGpuSwitchFanBrightnessGet(value);
    unlock(a);return status;
}
static NTSTATUS set(PVOID context,UCHAR value)
{
    TG_GPU_ADAPTER *a=context;
    PAGED_CODE();
    if(!a||value>100)return STATUS_INVALID_PARAMETER;
    NTSTATUS status=lock(a);if(!NT_SUCCESS(status))return status;
    status=(!a->Brightness.Available||a->Brightness.Stopping)?STATUS_DEVICE_NOT_READY:
        TgGpuSwitchFanBrightnessSet(value);
    unlock(a);return status;
}

NTSTATUS TgGpuBrightnessQuery(TG_GPU_ADAPTER *a,PQUERY_INTERFACE query)
{
    // Standard percent interface only. Nits/HDR/CABC would require measured
    // calibration and capabilities that the inherited link does not provide.
    static const GUID id={0xfde5bba4,0xb3f9,0x46fb,{0xbd,0xaa,0x07,0x28,0xce,0x31,0x00,0xb4}};
    PAGED_CODE();
    if(!a||!query||!query->InterfaceType)return STATUS_INVALID_PARAMETER;
    if(RtlCompareMemory(query->InterfaceType,&id,sizeof(id))!=sizeof(id) ||
       query->Version!=DXGK_BRIGHTNESS_INTERFACE_VERSION_1)return STATUS_NOT_SUPPORTED;
    if(query->Size<sizeof(DXGK_BRIGHTNESS_INTERFACE))return STATUS_BUFFER_TOO_SMALL;
    if(!query->Interface)return STATUS_INVALID_PARAMETER;
    if(!a->Panel.ChildReported ||
       (query->DeviceUid!=a->Panel.Boot.TargetId && query->DeviceUid!=DISPLAY_ADAPTER_HW_ID))
        return STATUS_NOT_SUPPORTED;
    NTSTATUS status=lock(a);if(!NT_SUCCESS(status))return status;
    // switchfan may start after the display adapter: probe again here, under
    // the gate so that a concurrent stop is never undone.
    if(!a->Brightness.Available && !a->Brightness.Stopping && TgGpuSwitchFanBrightnessBoard(a))
        (VOID)probe(a);
    if(!a->Brightness.Available)status=STATUS_NOT_SUPPORTED;
    else {
        DXGK_BRIGHTNESS_INTERFACE value={.Size=sizeof(value),.Version=DXGK_BRIGHTNESS_INTERFACE_VERSION_1,
            .Context=a,.InterfaceReference=reference,.InterfaceDereference=dereference,
            .GetPossibleBrightness=possible,.SetBrightness=set,.GetBrightness=get};
        reference(a);RtlCopyMemory(query->Interface,&value,sizeof(value));
    }
    unlock(a);return status;
}
