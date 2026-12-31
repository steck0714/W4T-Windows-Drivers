/* SPDX-License-Identifier: MIT */
#include <ntifs.h>
#include "thermal.h"

#define SWFAN_IOCTL_GET CTL_CODE(FILE_DEVICE_UNKNOWN,0x812,METHOD_BUFFERED,FILE_READ_ACCESS)
#define SWFAN_VERSION 3u
typedef struct { ULONG Version,Mode,ManualPercent,Duty,Temp,TempValid,Guard,Failsafe; } SWFAN_REPLY;

static NTSTATUS read_temperature(ULONG *temp)
{
    UNICODE_STRING name=RTL_CONSTANT_STRING(L"\\Device\\SwitchBacklight");
    OBJECT_ATTRIBUTES attributes;
    IO_STATUS_BLOCK iosb={0};
    SWFAN_REPLY reply={0};
    HANDLE handle=NULL;
    InitializeObjectAttributes(&attributes,&name,OBJ_CASE_INSENSITIVE|OBJ_KERNEL_HANDLE,NULL,NULL);
    NTSTATUS status=ZwCreateFile(&handle,GENERIC_READ|SYNCHRONIZE,&attributes,&iosb,
        NULL,0,FILE_SHARE_READ|FILE_SHARE_WRITE,FILE_OPEN,FILE_SYNCHRONOUS_IO_NONALERT,NULL,0);
    if(!NT_SUCCESS(status))return status;
    status=ZwDeviceIoControlFile(handle,NULL,NULL,NULL,&iosb,SWFAN_IOCTL_GET,NULL,0,&reply,sizeof(reply));
    (VOID)ZwClose(handle);
    if(!NT_SUCCESS(status))return status;
    if(iosb.Information!=sizeof(reply) || reply.Version!=SWFAN_VERSION || !reply.TempValid)
        return STATUS_DEVICE_DATA_ERROR;
    *temp=reply.Temp;
    return STATUS_SUCCESS;
}

static VOID report(TG_GPU_THERMAL *t,ULONG value)
{
    if(t->Reported==value+1u)return;
    t->Reported=value+1u;
    (VOID)RtlWriteRegistryValue(RTL_REGISTRY_SERVICES,L"tegragpurender\\Parameters",
                                L"ThermalLevel",REG_DWORD,&value,sizeof(value));
}

VOID TgGpuThermalPace(TG_GPU_THERMAL *t,PKEVENT stop)
{
    ULONGLONG now=KeQueryInterruptTime();
    if(now>=t->NextQuery) {
        ULONG temp=0;
        t->NextQuery=now+10000000ull;
        if(NT_SUCCESS(read_temperature(&temp))) {
            t->Level=tg_gpu_thermal_level(t->Level,temp);
            report(t,t->Level);
        } else {
            t->Level=0;
            report(t,MAXULONG-1u);
        }
    }
    ULONG delay=tg_gpu_thermal_delay_ms(t->Level);
    if(delay) {
        LARGE_INTEGER timeout={.QuadPart=-10000LL*(LONGLONG)delay};
        (VOID)KeWaitForSingleObject(stop,Executive,KernelMode,FALSE,&timeout);
    }
}
