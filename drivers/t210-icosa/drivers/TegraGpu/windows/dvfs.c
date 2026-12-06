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

NTSTATUS TgGpuDvfsStep(TG_GPU_HARDWARE *h, TG_GPU_WORK_QUEUE *q, BOOLEAN woke_for_work)
{
    PAGED_CODE();
    if (!h || !q) return STATUS_INVALID_PARAMETER;
    TG_GPU_DVFS *d = &h->Dvfs;
    if (!InterlockedCompareExchange(&d->Configured, 0, 0)) {
        if (d->WorkerSignal) KeClearEvent(d->WorkerSignal);
        return STATUS_SUCCESS;
    }
    ULONGLONG now = query_now_us();
    UINT32 prior_vote = d->EmcVoteWord, prior_rail = h->Clock.rail_uv;
    if (d->WorkerSignal) {
        bind_event(d, d->WorkerSignal);
        take_event(d, now);
    }
    if (!q->Engine || !h->Ready) return STATUS_SUCCESS;
    if (!d->EventDriven) {
        if (d->LegacyInitial) {
            d->LegacyInitial = FALSE;
            (VOID)poll_platform_state(d, now, TRUE);
            legacy_report(d, h, now);
        }
        if (d->Mode == TgGpuDvfsFixed && !InterlockedCompareExchange(&d->StablePowerRequested, 0, 0) &&
            d->EmcVoteWord == d->EmcAckWord && h->Clock.target_khz == d->BootKhz &&
            h->Clock.rail_uv == d->BootUv &&
            (!d->PolicyBridgeSupported || (now - d->LastPollUs) < TG_DVFS_POLL_INTERVAL_US))
            return STATUS_SUCCESS;
        if (!d->LastPollUs || (now - d->LastPollUs) >= TG_DVFS_POLL_INTERVAL_US)
            (VOID)poll_platform_state(d, now, FALSE);
        return step_clock(h, q, woke_for_work, now, d->EmcVoteWord != d->EmcAckWord, FALSE);
    }
    UINT32 reasons = d->PendingReasons;
    d->PendingReasons = 0;
    if (reasons && !d->ProviderDown) {
        BOOLEAN initial = (reasons & (TG_GPU_EVT_RESYNC | TG_GPU_EVT_PROVIDER_UP)) != 0;
        int32_t old_lo, old_hi;
        event_window(d, &old_lo, &old_hi);
        NTSTATUS pulled = poll_platform_state(d, now, initial || (reasons & TG_GPU_EVT_THERMAL));
        if (!NT_SUCCESS(pulled)) {
            event_failure(d, pulled, query_now_us());
            if (!d->EventDriven) {
                KeSetEvent(d->WorkerSignal, IO_NO_INCREMENT, FALSE);
                return STATUS_SUCCESS;
            }
        } else {
            d->ReconnectUs = 0;
            d->ReconnectDueUs = 0;
            if (d->LevelCompletion) {
                int32_t lo, hi;
                event_window(d, &lo, &hi);
                /* Compare authoritative windows, not two samples from
                 * different instants. Pace repeated same-window completions. */
                if (lo == old_lo && hi == old_hi) d->LevelRetryDueUs = now + TG_DVFS_POLL_INTERVAL_US;
            }
            if (initial) d->AbiReported = FALSE;
            if (!d->AbiReported) report_abi(d);
        }
    }
    d->LevelCompletion = FALSE;
    BOOLEAN local_only = d->ProviderDown || !d->EvtSeq;
    if (local_only) {
        d->TempValid = FALSE;
        d->ThermalRange = 0;
    }
    BOOLEAN emc_pending = !local_only && d->EmcVoteWord != d->EmcAckWord;
    BOOLEAN new_vote = d->EmcVoteWord != prior_vote;
    BOOLEAN retry = d->RetryDueUs && now >= d->RetryDueUs;
    BOOLEAN hud_due = !local_only && d->TelemetryPeriodUs && now >= d->TelemetryDueUs;
    if (!local_only && !reasons && retry && d->EmcFailureReportPending) report_emc_failure(d);
    NTSTATUS status = step_clock(h, q, woke_for_work, now,
        emc_pending && (new_vote || !d->RetryDueUs || retry), hud_due);
    if (!InterlockedCompareExchange(&d->Configured, 0, 0)) return status;
    if (!d->AboveFloor) d->DecayDueUs = 0;
    else if (!d->DecayDueUs || d->DecayDueUs <= now || woke_for_work)
        d->DecayDueUs = now + TG_DVFS_IDLE_HOLDOFF_US;
    if (local_only) return status;

    if (d->EmcVoteWord != d->EmcAckWord || d->EmcFailureReportPending) {
        if (!d->RetryDueUs || new_vote || retry) {
            d->RetryUs = !d->RetryDueUs || new_vote ? 20000 :
                (d->RetryUs < 250000 ? d->RetryUs * 2 : 500000);
            d->RetryDueUs = now + d->RetryUs;
        }
    } else d->RetryDueUs = 0;
    if (hud_due) d->TelemetryDueUs = now + d->TelemetryPeriodUs;
    if (hud_due || (reasons & TG_GPU_EVT_RAIL) || prior_rail != h->Clock.rail_uv)
        sample_rail(d, h);
    report_state(d, h);
    return status;
}
