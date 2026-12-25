/* SPDX-License-Identifier: MIT */
#include "adapter.h"
#include "switchfan_brightness.h"

/* Declared in ntifs.h only, which cannot be mixed with adapter.h. */
NTSYSAPI NTSTATUS NTAPI ZwDeviceIoControlFile(HANDLE,HANDLE,PIO_APC_ROUTINE,PVOID,PIO_STATUS_BLOCK,
    ULONG,PVOID,ULONG,PVOID,ULONG);

/* Must match drivers/SwitchFan/src/switchfan.c. */
#define SWBL_IOCTL_GET CTL_CODE(FILE_DEVICE_UNKNOWN,0x810,METHOD_BUFFERED,FILE_READ_ACCESS)
#define SWBL_IOCTL_SET CTL_CODE(FILE_DEVICE_UNKNOWN,0x811,METHOD_BUFFERED,FILE_WRITE_ACCESS)
#define SWBL_VERSION 2u
#define SWBL_MIN 8u
#define SWBL_MAX 255u
typedef struct { ULONG Version,Brightness,Duty,DisplayState; } SWBL_REPLY;

BOOLEAN TgGpuSwitchFanBrightnessBoard(const struct _TG_GPU_ADAPTER *a)
{
    if(!a || !a->Resources.Mapping[TgGpuHidrev])return FALSE;
    ULONG hidrev=READ_REGISTER_ULONG((PULONG)a->Resources.Mapping[TgGpuHidrev]);
    return hidrev!=MAXULONG && (hidrev&0xfff0)==0x2110;
}

/* The handle is not kept: an open handle would block removal of switchfan. */
static NTSTATUS request(ULONG code,PVOID in,ULONG in_bytes,PVOID out,ULONG out_bytes,ULONG_PTR *got)
{
    UNICODE_STRING name;
    /* Not RTL_CONSTANT_STRING: clang rejects it here under /WX (-Wsizeof-array-div). */
    OBJECT_ATTRIBUTES attributes;
    IO_STATUS_BLOCK iosb={0};
    HANDLE handle=NULL;
    RtlInitUnicodeString(&name,L"\\Device\\SwitchBacklight");
    InitializeObjectAttributes(&attributes,&name,OBJ_CASE_INSENSITIVE|OBJ_KERNEL_HANDLE,NULL,NULL);
    NTSTATUS status=ZwCreateFile(&handle,GENERIC_READ|GENERIC_WRITE|SYNCHRONIZE,&attributes,&iosb,
        NULL,0,FILE_SHARE_READ|FILE_SHARE_WRITE,FILE_OPEN,FILE_SYNCHRONOUS_IO_NONALERT,NULL,0);
    if(!NT_SUCCESS(status))return status;
    status=ZwDeviceIoControlFile(handle,NULL,NULL,NULL,&iosb,code,in,in_bytes,out,out_bytes);
    if(got)*got=NT_SUCCESS(status)?iosb.Information:0;
    (VOID)ZwClose(handle);
    return status;
}

NTSTATUS TgGpuSwitchFanBrightnessGet(UCHAR *percent)
{
    SWBL_REPLY reply={0};
    ULONG_PTR got=0;
    if(!percent)return STATUS_INVALID_PARAMETER;
    NTSTATUS status=request(SWBL_IOCTL_GET,NULL,0,&reply,sizeof(reply),&got);
    if(!NT_SUCCESS(status))return status;
    if(got!=sizeof(reply) || reply.Version!=SWBL_VERSION ||
       reply.Brightness<SWBL_MIN || reply.Brightness>SWBL_MAX)
        return STATUS_DEVICE_PROTOCOL_ERROR;
    *percent=(UCHAR)(((reply.Brightness-SWBL_MIN)*100u+(SWBL_MAX-SWBL_MIN)/2u)/(SWBL_MAX-SWBL_MIN));
    return STATUS_SUCCESS;
}

NTSTATUS TgGpuSwitchFanBrightnessSet(UCHAR percent)
{
    if(percent>100)return STATUS_INVALID_PARAMETER;
    ULONG level=SWBL_MIN+(percent*(SWBL_MAX-SWBL_MIN)+50u)/100u;
    return request(SWBL_IOCTL_SET,&level,sizeof(level),NULL,0,NULL);
}
