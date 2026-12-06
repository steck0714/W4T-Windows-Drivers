/* SPDX-License-Identifier: MIT */
/* Erista has no runtime DVFS: the GPU runs the fixed profile programmed by the
 * T210 clock object (460.8 MHz default, 768 MHz opt-in via /DTG_GPU_RENDER_KHZ).
 * The T214 policy/EMC-vote bridge belongs to SwitchFan, which Erista does not
 * use, so every hook is inert. Configured stays 0, which keeps the worker from
 * ever calling TgGpuDvfsStep or the wait-timeout helper. */
#include "dvfs.h"
#include "hardware.h"

VOID TgGpuDvfsAttach(struct _TG_GPU_HARDWARE *Hardware,
    struct _TG_GPU_PLATFORM *Platform, struct _TG_GPU_WORK_QUEUE *Queue)
{
    UNREFERENCED_PARAMETER(Queue);
    if(!Hardware)return;
    Hardware->Dvfs.Platform=Platform;
    InterlockedExchange(&Hardware->Dvfs.Configured,0);
}
PLARGE_INTEGER TgGpuDvfsWaitTimeout(const TG_GPU_DVFS *Dvfs,LARGE_INTEGER *Storage)
{ UNREFERENCED_PARAMETER(Dvfs);UNREFERENCED_PARAMETER(Storage);return NULL; }
VOID TgGpuDvfsArmPlatformEvent(TG_GPU_DVFS *Dvfs,PRKEVENT Signal,BOOLEAN Busy)
{ UNREFERENCED_PARAMETER(Dvfs);UNREFERENCED_PARAMETER(Signal);UNREFERENCED_PARAMETER(Busy); } /* no SwitchFan provider on Erista */
VOID TgGpuDvfsNoteServiceBegin(TG_GPU_DVFS *Dvfs){ UNREFERENCED_PARAMETER(Dvfs); }
VOID TgGpuDvfsNoteServiceComplete(TG_GPU_DVFS *Dvfs){ UNREFERENCED_PARAMETER(Dvfs); }
VOID TgGpuDvfsSetStablePower(TG_GPU_DVFS *Dvfs,BOOLEAN Enabled)
{ if(Dvfs)InterlockedExchange(&Dvfs->StablePowerRequested,Enabled?1:0); }
NTSTATUS TgGpuDvfsStep(struct _TG_GPU_HARDWARE *Hardware,
    struct _TG_GPU_WORK_QUEUE *Queue,BOOLEAN WokeForWork)
{
    UNREFERENCED_PARAMETER(Hardware);UNREFERENCED_PARAMETER(Queue);UNREFERENCED_PARAMETER(WokeForWork);
    return STATUS_SUCCESS;
}
