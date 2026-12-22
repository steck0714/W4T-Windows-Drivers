/* SPDX-License-Identifier: MIT
 * Erista brightness: the real panel_brightness.c and switchfan_brightness.c
 * against a model of switchfan.sys's \Device\SwitchBacklight. Host model only:
 * no WDK ABI, IRQL or hardware acceptance. */
#include <ntddk.h>
#include <assert.h>
#include <stdio.h>

/* Replace the two Windows-layer headers that need the real WDK. */
#define TG_GPU_DISPATCH_WAIT_H
#define TG_GPU_ADAPTER_H
#include "../windows/panel_brightness.h"

enum { TgGpuHidrev };
typedef struct _TG_GPU_ADAPTER {
    struct { PVOID Mapping[1]; } Resources;
    struct { BOOLEAN ChildReported; struct { ULONG TargetId; } Boot; } Panel;
    TG_GPU_BRIGHTNESS Brightness;
} TG_GPU_ADAPTER;
NTSTATUS TgGpuBrightnessQuery(TG_GPU_ADAPTER *, PQUERY_INTERFACE);

static NTSTATUS gate_result;
static NTSTATUS TgGpuWaitForGate(KMUTEX *gate, PVOID stop)
{
    (void)stop;
    assert(!gate->held);
    if (gate_result == STATUS_SUCCESS) gate->held = 1;
    return gate_result;
}

#include "../windows/panel_brightness.c"
#include "../windows/switchfan_brightness.c"

/* switchfan.sys model. */
static BOOLEAN present;
static ULONG level, version, reply_bytes, opens, closes, sets;

LONG KeReleaseMutex(KMUTEX *gate, BOOLEAN wait)
{ assert(gate->held && !wait); gate->held = 0; return 0; }
LONG InterlockedIncrement(volatile LONG *v) { return ++*v; }
LONG InterlockedDecrement(volatile LONG *v) { return --*v; }
ULONG READ_REGISTER_ULONG(PULONG p) { return *p; }
size_t RtlCompareMemory(const void *a, const void *b, size_t n)
{ return memcmp(a, b, n) ? 0 : n; }
NTSTATUS ZwCreateFile(HANDLE *h, ULONG access, OBJECT_ATTRIBUTES *o, IO_STATUS_BLOCK *io,
    PLARGE_INTEGER size, ULONG attributes, ULONG share, ULONG disposition, ULONG options,
    PVOID ea, ULONG ea_bytes)
{
    (void)access; (void)io; (void)size; (void)attributes; (void)share; (void)disposition;
    (void)ea; (void)ea_bytes;
    assert(!wcscmp(o->Name->Buffer, L"\\Device\\SwitchBacklight"));
    assert(options == FILE_SYNCHRONOUS_IO_NONALERT);
    if (!present) return STATUS_OBJECT_NAME_NOT_FOUND;
    ++opens; *h = &present; return STATUS_SUCCESS;
}
NTSTATUS ZwClose(HANDLE h) { assert(h == &present); ++closes; return STATUS_SUCCESS; }
NTSTATUS ZwDeviceIoControlFile(HANDLE h, HANDLE event, PIO_APC_ROUTINE apc, PVOID context,
    PIO_STATUS_BLOCK io, ULONG code, PVOID in, ULONG in_bytes, PVOID out, ULONG out_bytes)
{
    (void)event; (void)apc; (void)context;
    assert(h == &present);
    if (code == 0x00226040u) { /* IOCTL_SWBL_GET, as switchfan.c numbers it */
        assert(out_bytes == 16);
        const ULONG reply[4] = { version, level, 0, 1 };
        memcpy(out, reply, sizeof(reply));
        io->Information = reply_bytes;
    } else {
        assert(code == 0x0022A044u && in_bytes == 4); /* IOCTL_SWBL_SET */
        memcpy(&level, in, 4); ++sets; io->Information = 0;
    }
    return io->Status = STATUS_SUCCESS;
}

int main(void)
{
    static const GUID id = {0xfde5bba4,0xb3f9,0x46fb,{0xbd,0xaa,7,0x28,0xce,0x31,0,0xb4}};
    ULONG hidrev = 0x2110;
    TG_GPU_ADAPTER a;
    DXGK_BRIGHTNESS_INTERFACE out;
    memset(&a, 0, sizeof(a));
    a.Resources.Mapping[TgGpuHidrev] = &hidrev;
    a.Panel.ChildReported = TRUE; a.Panel.Boot.TargetId = 7;
    a.Brightness.Stopping = TRUE; /* as AddDevice leaves it */
    QUERY_INTERFACE q = { &id, sizeof(out), 1, (PINTERFACE)(void *)&out, 7 };
    present = FALSE; level = 255; version = 2; reply_bytes = 16;

    /* Not started: no probe, even if switchfan is there. */
    present = TRUE;
    assert(TgGpuBrightnessQuery(&a, &q) == STATUS_NOT_SUPPORTED && !opens);
    /* switchfan starts after the display adapter. */
    present = FALSE;
    assert(TgGpuBrightnessStart(&a) == STATUS_OBJECT_NAME_NOT_FOUND);
    assert(TgGpuBrightnessQuery(&a, &q) == STATUS_NOT_SUPPORTED);
    present = TRUE;
    q.Size = sizeof(out) - 1; assert(TgGpuBrightnessQuery(&a, &q) == STATUS_BUFFER_TOO_SMALL);
    q.Size = sizeof(out); q.DeviceUid = 8; assert(TgGpuBrightnessQuery(&a, &q) == STATUS_NOT_SUPPORTED);
    q.DeviceUid = 7; q.Version = 3; assert(TgGpuBrightnessQuery(&a, &q) == STATUS_NOT_SUPPORTED);
    q.Version = 1;
    assert(TgGpuBrightnessQuery(&a, &q) == STATUS_SUCCESS && a.Brightness.References == 1);

    UCHAR count = 0, value = 0, levels[102];
    memset(levels, 0xa5, sizeof(levels));
    assert(out.GetPossibleBrightness(out.Context, 0, &count, NULL) == STATUS_BUFFER_TOO_SMALL && count == 101);
    assert(out.GetPossibleBrightness(out.Context, 100, &count, levels) == STATUS_BUFFER_TOO_SMALL && levels[0] == 0xa5);
    assert(out.GetPossibleBrightness(out.Context, 101, &count, levels) == STATUS_SUCCESS && levels[101] == 0xa5);
    for (unsigned i = 0; i <= 100; ++i) assert(levels[i] == i);

    /* Percent <-> switchfan's 8..255, every step round-trips. */
    assert(out.SetBrightness(out.Context, 101) == STATUS_INVALID_PARAMETER && !sets);
    for (unsigned i = 0; i <= 100; ++i) {
        assert(out.SetBrightness(out.Context, (UCHAR)i) == STATUS_SUCCESS && level >= 8 && level <= 255);
        assert(out.GetBrightness(out.Context, &value) == STATUS_SUCCESS && value == i);
    }
    assert(level == 255);

    /* Bad replies from the other driver are refused. */
    version = 3; assert(out.GetBrightness(out.Context, &value) == STATUS_DEVICE_PROTOCOL_ERROR); version = 2;
    reply_bytes = 8; assert(out.GetBrightness(out.Context, &value) == STATUS_DEVICE_PROTOCOL_ERROR); reply_bytes = 16;
    level = 7; assert(out.GetBrightness(out.Context, &value) == STATUS_DEVICE_PROTOCOL_ERROR); level = 255;

    ULONG before = sets;
    gate_result = STATUS_IO_TIMEOUT;
    assert(out.SetBrightness(out.Context, 30) == STATUS_IO_TIMEOUT && sets == before);
    gate_result = STATUS_SUCCESS;

    /* Stop is final until the next start. */
    out.InterfaceReference(out.Context); assert(a.Brightness.References == 2);
    assert(TgGpuBrightnessStop(&a) == STATUS_SUCCESS);
    assert(out.GetBrightness(out.Context, &value) == STATUS_DEVICE_NOT_READY);
    assert(out.SetBrightness(out.Context, 30) == STATUS_DEVICE_NOT_READY && sets == before);
    before = opens;
    assert(TgGpuBrightnessQuery(&a, &q) == STATUS_NOT_SUPPORTED && opens == before);
    out.InterfaceDereference(out.Context); out.InterfaceDereference(out.Context);
    assert(!a.Brightness.References);
    assert(TgGpuBrightnessStart(&a) == STATUS_SUCCESS && a.Brightness.Available);

    /* Another SoC never talks to switchfan. */
    TG_GPU_ADAPTER other = a;
    hidrev = 0x2120; other.Brightness.Available = FALSE; other.Brightness.Stopping = FALSE;
    before = opens;
    assert(TgGpuBrightnessStart(&other) == STATUS_SUCCESS && !other.Brightness.Available);
    assert(TgGpuBrightnessQuery(&other, &q) == STATUS_NOT_SUPPORTED && opens == before);

    assert(opens == closes && !a.Brightness.Gate.held);
    puts("Erista brightness: interface, percent mapping, late switchfan, stop/start, bad replies: PASS (host model)");
    return 0;
}
