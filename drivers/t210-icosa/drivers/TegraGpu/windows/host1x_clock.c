/* SPDX-License-Identifier: MIT */
/* Erista has no SwitchFan clock owner. Windows inherits the boot chain's state:
 * hekate (bdk/soc/clock.c) leaves PLLP at 408 MHz and Host1x on PLLP/DIV2.5 =
 * 163.2 MHz, and sets vdd_core (MAX77620 SD0) to 1.125 V (bdk/soc/hw_init.c).
 * This "lease" therefore only records the quiesce callback and reports the core
 * rail the boot chain left: MAX77620 SD0 = 600 mV + reg[6:0] * 12.5 mV. The
 * adapter reads PLLP_BASE and the Host1x source word itself through read-only
 * resource views and refuses to start unless both look as hekate leaves them. */
#include "host1x_clock.h"
#include "pmic.h"

#define MAX77620_REG_SD0 0x16u

struct _TG_HOST1X_CLOCK_LEASE {
    TG_HOST1X_QUIESCE Quiesce;
    PVOID Context;
    ULONG CoreFloorUv;
};
static TG_HOST1X_CLOCK_LEASE g_Lease;
static volatile LONG g_LeaseInUse;

_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS TgHost1xClockAcquire(TG_GPU_PLATFORM *Platform,
    TG_HOST1X_QUIESCE Quiesce, PVOID Context, TG_HOST1X_CLOCK_LEASE **Lease,
    const char **Stage)
{
    struct tg_gpu_pmic_request request={TG_GPU_PMIC_MAX77620,MAX77620_REG_SD0,0,0};
    NTSTATUS status;
    PAGED_CODE();
    if(!Platform||!Lease)return STATUS_INVALID_PARAMETER;
    *Lease=NULL;
    if(Stage)*Stage="core rail readback";
    if(InterlockedCompareExchange(&g_LeaseInUse,1,0))return STATUS_DEVICE_BUSY;
    status=TgGpuPlatformRequest(Platform,&request);
    if(!NT_SUCCESS(status)){InterlockedExchange(&g_LeaseInUse,0);return status;}
    g_Lease.Quiesce=Quiesce;
    g_Lease.Context=Context;
    g_Lease.CoreFloorUv=600000u+(request.value&0x7Fu)*12500u;
    if(Stage)*Stage="Erista inherited clocks";
    *Lease=&g_Lease;
    return STATUS_SUCCESS;
}
BOOLEAN TgHost1xClockHeld(TG_HOST1X_CLOCK_LEASE *Lease,ULONG *PllpBase,ULONG *CoreBootFloorUv)
{
    /* PllpBase is not owned here; the adapter overwrites it from PLLP_BASE. */
    if(PllpBase)*PllpBase=0;
    if(CoreBootFloorUv)*CoreBootFloorUv=Lease?Lease->CoreFloorUv:0;
    return Lease==&g_Lease&&g_LeaseInUse;
}
_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS TgHost1xClockRelease(TG_HOST1X_CLOCK_LEASE **Lease)
{
    PAGED_CODE();
    if(!Lease||!*Lease)return STATUS_SUCCESS;
    if(*Lease!=&g_Lease)return STATUS_INVALID_PARAMETER;
    *Lease=NULL;
    RtlZeroMemory(&g_Lease,sizeof g_Lease);
    InterlockedExchange(&g_LeaseInUse,0);
    return STATUS_SUCCESS;
}
