/* SPDX-License-Identifier: GPL-2.0-only
 * WinxRemapFlt - the Windows side of WinxRemapDxe.
 *
 * On a FAT volume that has \switchroot\winx\windows\EFI and no \EFI of its own, an open of \EFI\... is re-parsed to
 * \switchroot\winx\windows\EFI\... .  This works on file NAMES only: the driver never reads or writes a sector, a
 * directory entry or the FAT, so it cannot leave the file system inconsistent.  All real I/O is done by fastfat on the
 * real files.  Limit: a directory listing of the root does not show "EFI"; opening it by path works.
 * Approach as in Microsoft's SimRep sample (name replacement + STATUS_REPARSE). */
#include <fltKernel.h>
#include "winxpath.h"

static PFLT_FILTER gFilter;

#define LOG(...) DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL, "WinxRemapFlt: " __VA_ARGS__)

/* Does directory <volume><suffix> exist?  Asked below this instance only, so it never goes through our own callback. */
static NTSTATUS DirStatus(PCFLT_RELATED_OBJECTS Obj, PCUNICODE_STRING Volume, PCWSTR Suffix)
{
    WCHAR buffer[260];
    UNICODE_STRING path;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK iosb;
    HANDLE handle;
    NTSTATUS status;

    path.Buffer = buffer;
    path.Length = 0;
    path.MaximumLength = sizeof(buffer);
    RtlCopyUnicodeString(&path, Volume);
    status = RtlAppendUnicodeToString(&path, Suffix);
    if (!NT_SUCCESS(status)) return status;
    InitializeObjectAttributes(&oa, &path, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    status = FltCreateFile(gFilter, Obj->Instance, &handle, FILE_READ_ATTRIBUTES | SYNCHRONIZE, &oa, &iosb, NULL,
                           FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, FILE_OPEN,
                           FILE_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0, IO_IGNORE_SHARE_ACCESS_CHECK);
    if (NT_SUCCESS(status)) FltClose(handle);
    return status;
}

/* Stay attached only to the one volume that needs it. */
static NTSTATUS FLTAPI InstanceSetup(PCFLT_RELATED_OBJECTS Obj, FLT_INSTANCE_SETUP_FLAGS Flags,
                                     DEVICE_TYPE DeviceType, FLT_FILESYSTEM_TYPE FsType)
{
    WCHAR buffer[128];
    UNICODE_STRING volume;
    ULONG needed = 0;

    UNREFERENCED_PARAMETER(Flags);
    if (DeviceType != FILE_DEVICE_DISK_FILE_SYSTEM || FsType != FLT_FSTYPE_FAT) return STATUS_FLT_DO_NOT_ATTACH;
    volume.Buffer = buffer;
    volume.Length = 0;
    volume.MaximumLength = sizeof(buffer);
    if (!NT_SUCCESS(FltGetVolumeName(Obj->Volume, &volume, &needed))) return STATUS_FLT_DO_NOT_ATTACH;
    if (!NT_SUCCESS(DirStatus(Obj, &volume, WINX_REAL_EFI))) return STATUS_FLT_DO_NOT_ATTACH;
    /* A real \EFI wins: redirect only when it is positively absent. */
    if (DirStatus(Obj, &volume, WINX_ROOT_EFI) != STATUS_OBJECT_NAME_NOT_FOUND) return STATUS_FLT_DO_NOT_ATTACH;
    LOG("redirecting \\EFI on %wZ\n", &volume);
    return STATUS_SUCCESS;
}

static FLT_PREOP_CALLBACK_STATUS FLTAPI PreCreate(PFLT_CALLBACK_DATA Data, PCFLT_RELATED_OBJECTS Obj, PVOID *Context)
{
    static const WCHAR prefix[] = WINX_PREFIX;
    const USHORT prefixBytes = sizeof(prefix) - sizeof(WCHAR);
    PFLT_FILE_NAME_INFORMATION name = NULL;
    PWCHAR target;
    ULONG restBytes, total;
    NTSTATUS status;
    BOOLEAN targetDirectory;

    UNREFERENCED_PARAMETER(Context);
    if (FlagOn(Data->Iopb->OperationFlags, SL_OPEN_PAGING_FILE) ||
        FlagOn(Data->Iopb->Parameters.Create.Options, FILE_OPEN_BY_FILE_ID) ||
        FlagOn(Obj->FileObject->Flags, FO_VOLUME_OPEN))
        return FLT_PREOP_SUCCESS_NO_CALLBACK;

    /* SL_OPEN_TARGET_DIRECTORY is the open that precedes a rename or hard link.  With the flag set the name comes back
     * without its last component, and replacing the file object's name with that would move the target elsewhere.  Ask
     * for the full name with the flag cleared (kept out of the name cache), then put it back, as SimRep does. */
    targetDirectory = BooleanFlagOn(Data->Iopb->OperationFlags, SL_OPEN_TARGET_DIRECTORY);
    if (targetDirectory) ClearFlag(Data->Iopb->OperationFlags, SL_OPEN_TARGET_DIRECTORY);
    status = FltGetFileNameInformation(Data, FLT_FILE_NAME_OPENED |
                                       (targetDirectory ? FLT_FILE_NAME_QUERY_FILESYSTEM_ONLY : FLT_FILE_NAME_QUERY_DEFAULT),
                                       &name);
    if (targetDirectory) SetFlag(Data->Iopb->OperationFlags, SL_OPEN_TARGET_DIRECTORY);
    if (!NT_SUCCESS(status)) return FLT_PREOP_SUCCESS_NO_CALLBACK;
    if (!NT_SUCCESS(FltParseFileNameInformation(name)) || name->Name.Length < name->Volume.Length)
        goto pass;
    restBytes = name->Name.Length - name->Volume.Length;
    if (!winx_is_root_efi((const unsigned short *)(name->Name.Buffer + name->Volume.Length / sizeof(WCHAR)),
                          restBytes / sizeof(WCHAR)))
        goto pass;

    total = (ULONG)name->Volume.Length + prefixBytes + restBytes;
    if (total > MAXUSHORT) goto pass;
    target = ExAllocatePoolWithTag(PagedPool, total, 'xniW');
    if (!target) goto pass;
    RtlCopyMemory(target, name->Name.Buffer, name->Volume.Length);
    RtlCopyMemory((PUCHAR)target + name->Volume.Length, prefix, prefixBytes);
    RtlCopyMemory((PUCHAR)target + name->Volume.Length + prefixBytes,
                  (PUCHAR)name->Name.Buffer + name->Volume.Length, restBytes);
    status = IoReplaceFileObjectName(Obj->FileObject, target, (USHORT)total);
    ExFreePoolWithTag(target, 'xniW');
    if (!NT_SUCCESS(status)) goto pass;
    FltReleaseFileNameInformation(name);
    Data->IoStatus.Status = STATUS_REPARSE;
    Data->IoStatus.Information = IO_REPARSE;
    return FLT_PREOP_COMPLETE;

pass:
    FltReleaseFileNameInformation(name);
    return FLT_PREOP_SUCCESS_NO_CALLBACK;
}

/* "Fast" attribute queries carry no name we can replace: make the I/O manager send a normal create instead. */
static FLT_PREOP_CALLBACK_STATUS FLTAPI PreNetworkQueryOpen(PFLT_CALLBACK_DATA Data, PCFLT_RELATED_OBJECTS Obj,
                                                            PVOID *Context)
{
    UNREFERENCED_PARAMETER(Data);
    UNREFERENCED_PARAMETER(Obj);
    UNREFERENCED_PARAMETER(Context);
    return FLT_PREOP_DISALLOW_FASTIO;
}

static NTSTATUS FLTAPI Unload(FLT_FILTER_UNLOAD_FLAGS Flags)
{
    UNREFERENCED_PARAMETER(Flags);
    FltUnregisterFilter(gFilter);
    return STATUS_SUCCESS;
}

static const FLT_OPERATION_REGISTRATION Operations[] = {
    { IRP_MJ_CREATE, 0, PreCreate, NULL, NULL },
    { IRP_MJ_NETWORK_QUERY_OPEN, 0, PreNetworkQueryOpen, NULL, NULL },
    { IRP_MJ_OPERATION_END, 0, NULL, NULL, NULL }
};

static const FLT_REGISTRATION Registration = {
    .Size = sizeof(FLT_REGISTRATION),
    .Version = FLT_REGISTRATION_VERSION,
    .OperationRegistration = Operations,
    .FilterUnloadCallback = Unload,
    .InstanceSetupCallback = InstanceSetup,
};

DRIVER_INITIALIZE DriverEntry;
NTSTATUS DriverEntry(PDRIVER_OBJECT Driver, PUNICODE_STRING RegistryPath)
{
    NTSTATUS status;

    UNREFERENCED_PARAMETER(RegistryPath);
    status = FltRegisterFilter(Driver, &Registration, &gFilter);
    if (!NT_SUCCESS(status)) return status;
    status = FltStartFiltering(gFilter);
    if (!NT_SUCCESS(status)) FltUnregisterFilter(gFilter);
    return status;
}
