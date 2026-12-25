/* SPDX-License-Identifier: MIT
 * Just enough kernel declarations to build the two brightness sources on a
 * host. Not the WDK: it checks logic, not ABI. */
#ifndef TG_TEST_NTDDK_H
#define TG_TEST_NTDDK_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <wchar.h>

typedef void VOID, *PVOID, *HANDLE, *PIO_APC_ROUTINE;
typedef int32_t NTSTATUS, LONG;
typedef uint32_t ULONG, *PULONG, UINT;
typedef uintptr_t ULONG_PTR;
typedef uint8_t UCHAR, *PUCHAR, BOOLEAN;
typedef long long LARGE_INTEGER, *PLARGE_INTEGER;
typedef struct { int held; } KMUTEX;
typedef struct { const wchar_t *Buffer; } UNICODE_STRING;
typedef struct { UNICODE_STRING *Name; } OBJECT_ATTRIBUTES;
typedef struct { NTSTATUS Status; ULONG_PTR Information; } IO_STATUS_BLOCK, *PIO_STATUS_BLOCK;
typedef struct { uint32_t Data1; uint16_t Data2, Data3; uint8_t Data4[8]; } GUID;

#define TRUE 1
#define FALSE 0
#define MAXULONG 0xffffffffu
#define NTSYSAPI
#define NTAPI
#define PAGED_CODE() ((void)0)
#define UNREFERENCED_PARAMETER(x) ((void)(x))
#define NT_SUCCESS(s) ((NTSTATUS)(s) >= 0)
#define STATUS_SUCCESS ((NTSTATUS)0)
#define STATUS_INVALID_PARAMETER ((NTSTATUS)0xC000000Du)
#define STATUS_BUFFER_TOO_SMALL ((NTSTATUS)0xC0000023u)
#define STATUS_DEVICE_NOT_READY ((NTSTATUS)0xC00000A3u)
#define STATUS_IO_TIMEOUT ((NTSTATUS)0xC00000B5u)
#define STATUS_NOT_SUPPORTED ((NTSTATUS)0xC00000BBu)
#define STATUS_DEVICE_PROTOCOL_ERROR ((NTSTATUS)0xC0000186u)
#define STATUS_OBJECT_NAME_NOT_FOUND ((NTSTATUS)0xC0000034u)

#define FILE_DEVICE_UNKNOWN 0x22
#define METHOD_BUFFERED 0
#define FILE_READ_ACCESS 1
#define FILE_WRITE_ACCESS 2
#define CTL_CODE(t,f,m,a) (((ULONG)(t) << 16) | ((ULONG)(a) << 14) | ((ULONG)(f) << 2) | (ULONG)(m))
#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define SYNCHRONIZE 0x00100000u
#define FILE_SHARE_READ 1
#define FILE_SHARE_WRITE 2
#define FILE_OPEN 1
#define FILE_SYNCHRONOUS_IO_NONALERT 0x20
#define OBJ_CASE_INSENSITIVE 0x40
#define OBJ_KERNEL_HANDLE 0x200
#define RTL_CONSTANT_STRING(s) { (s) }
static inline void RtlInitUnicodeString(UNICODE_STRING *u, const wchar_t *s) { u->Buffer = s; }
#define InitializeObjectAttributes(p,n,a,r,s) ((p)->Name = (n))

NTSTATUS ZwCreateFile(HANDLE *, ULONG, OBJECT_ATTRIBUTES *, IO_STATUS_BLOCK *, PLARGE_INTEGER,
    ULONG, ULONG, ULONG, ULONG, PVOID, ULONG);
NTSTATUS ZwClose(HANDLE);
ULONG READ_REGISTER_ULONG(PULONG);
LONG KeReleaseMutex(KMUTEX *, BOOLEAN);
LONG InterlockedIncrement(volatile LONG *);
LONG InterlockedDecrement(volatile LONG *);
size_t RtlCompareMemory(const void *, const void *, size_t);
#define RtlCopyMemory(d,s,n) memcpy((d),(s),(n))
#endif
