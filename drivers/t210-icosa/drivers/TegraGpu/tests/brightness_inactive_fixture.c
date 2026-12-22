/* SPDX-License-Identifier: MIT
 * Existing LCD scanout controls have no DSI resource/brightness owner.
 * The switchfan.sys forwarding is exercised by tests/test_brightness.c.
 */
#include "../windows/adapter.h"
__declspec(dllimport) void __stdcall ExitProcess(ULONG);
NTSTATUS TgGpuBrightnessStop(TG_GPU_ADAPTER *a)
{
    if(a->Brightness.Available)ExitProcess(__LINE__);
    return STATUS_SUCCESS;
}
NTSTATUS TgGpuBrightnessPower(TG_GPU_ADAPTER *a,BOOLEAN active)
{
    UNREFERENCED_PARAMETER(active);
    return TgGpuBrightnessStop(a);
}
