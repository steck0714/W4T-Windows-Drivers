/* SPDX-License-Identifier: GPL-2.0-only
 * Can this boot enter SC7 (PSCI SYSTEM_SUSPEND) on Erista?  Read only: nothing is written, nothing is suspended.
 * Facts checked against CTCaer/switch-l4t-atf ed2ef6b and CTCaer/hekate bootloader/l4t/l4t.c:
 *   - BL31 removes SYSTEM_SUSPEND from PSCI unless it got sc7entry-fw (plat/nvidia/tegra/common/tegra_pm.c
 *     plat_setup_psci_ops + soc/t210/plat_setup.c plat_supports_system_suspend), so PSCI_FEATURES answers it.
 *   - hekate writes the SC7 exit firmware address to PMC_SCRATCH1 for the boot ROM (_l4t_sc7_exit_config):
 *     SECFW_BASE + 64 KiB = 0xFFE10000 (1 MiB TZDRAM) or 0xFF710000 (8 MiB TZDRAM). */
#include "sc7check.h"

#define HIDREV              0x70000804u
#define PMC_SCRATCH1        0x7000e454u
#define PSCI_VERSION        0x84000000u
#define PSCI_FEATURES       0x8400000au
#define PSCI_CPU_OFF        0x84000002u
#define PSCI_CPU_SUSPEND64  0xc4000001u
#define PSCI_AFFINITY64     0xc4000004u
#define PSCI_SYS_SUSPEND64  0xc400000eu

sc7_result sc7_check(const sc7_io *io)
{
    uint32_t id, scratch1, cpu;
    int64_t suspend;

    id = io->read32(io->ctx, HIDREV);
    io->log(io->ctx, "HIDREV", id);
    if ((id & 0xfff0u) != 0x2110u) return SC7_WRONG_SOC;    /* Mariko has another SC7 path (BPMP-FW) */

    io->log(io->ctx, "PSCI_VERSION", (uint64_t)io->smc(io->ctx, PSCI_VERSION, 0, 0));
    io->log(io->ctx, "PSCI_FEATURES(CPU_OFF)", (uint64_t)io->smc(io->ctx, PSCI_FEATURES, PSCI_CPU_OFF, 0));
    io->log(io->ctx, "PSCI_FEATURES(CPU_SUSPEND)", (uint64_t)io->smc(io->ctx, PSCI_FEATURES, PSCI_CPU_SUSPEND64, 0));
    suspend = io->smc(io->ctx, PSCI_FEATURES, PSCI_SYS_SUSPEND64, 0);
    io->log(io->ctx, "PSCI_FEATURES(SYSTEM_SUSPEND), 0 = offered", (uint64_t)suspend);
    /* SYSTEM_SUSPEND needs every other core off: 0 = on, 1 = off, 2 = turning on */
    for (cpu = 1; cpu < 4; cpu++)
        io->log(io->ctx, "AFFINITY_INFO of another core (number in the low byte, state above)",
                ((uint64_t)io->smc(io->ctx, PSCI_AFFINITY64, cpu, 0) << 8) | cpu);
    scratch1 = io->read32(io->ctx, PMC_SCRATCH1);
    io->log(io->ctx, "PMC_SCRATCH1 (SC7 exit firmware address)", scratch1);

    if (suspend < 0) return SC7_NOT_OFFERED;
    if (scratch1 != 0xffe10000u && scratch1 != 0xff710000u) return SC7_NO_EXIT_ADDRESS;
    return SC7_READY;
}

const char *sc7_result_name(sc7_result r)
{
    static const char *const n[] = {
        "READY (BL31 offers SYSTEM_SUSPEND and the exit address is set; entering and waking is NOT tested)",
        "NOT_OFFERED (BL31 has no SYSTEM_SUSPEND: it got no sc7entry-fw)",
        "NO_EXIT_ADDRESS (offered, but PMC_SCRATCH1 is not an SC7 exit address hekate uses: do not suspend)",
        "WRONG_SOC (Erista / T210 only; nothing was called)" };
    return n[r];
}
