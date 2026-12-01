/* SPDX-License-Identifier: MIT */
/* power_snapshot.c - print the boot-time power state the TegraGpu KMD saved
 * before it powered the GPU (PMC power gate / clamp, CAR Y clock + reset,
 * MC flush). Read-only: one D3DKMTQueryAdapterInfo(UMDRIVERPRIVATE) call, no
 * escapes, no register writes.
 *
 * Why: the NVDEC (PMC bit 25) / NVJPG (bit 26) state Hekate/Horizon leave
 * behind on Erista is the one input the cold power-up path still guesses.
 * The Lite value is measured (NVDEC_INHERITED_POWER_20261116.json); Erista's
 * is not. Run this once with the driver started, send PowerSnapshot.txt.
 *
 * Build (x64 runs on Windows 11 ARM64 through emulation):
 *   x86_64-w64-mingw32-gcc -O2 -Wall -Wextra -static -o power_snapshot.exe power_snapshot.c -lgdi32
 * Host decode test:  gcc -DPOWERSNAP_TEST -Wall -Wextra -o t power_snapshot.c && ./t
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Mirrors windows/adapter_abi.h + windows/nvdec_abi.h (152 bytes total). */
struct adapter_info { uint32_t version, size, flags, reserved; uint64_t memory_budget_bytes;
                      uint32_t vendor, chipset, sm, gr_class; uint32_t luid_low; int32_t luid_high; };
struct nvdec_info { uint32_t version, size, flags, resource_mask, status, hidrev, powergate_status, clock_y,
                    reset_y, nvdec_clock_source, nvjpg_clock_source, smmu_config, smmu_host1x_asid,
                    smmu_nvdec_asid, smmu_nvjpg_asid, map_status; };
struct client_info { uint32_t version, size, flags, en0, en1, en3, mc_flush, mc_flush_status,
                     pmc_clamp_status, pmc_toggle; };
struct reply { struct adapter_info base; struct nvdec_info nvdec; struct client_info clients; };
typedef char size_check[sizeof(struct reply) == 152 ? 1 : -1];

#define PG_NVDEC (1u << 25) /* hekate bdk/soc/pmc.h POWER_RAIL_NVDEC */
#define PG_NVJPG (1u << 26) /* POWER_RAIL_NVJPG */
#define QUERY_FLAG_BOOT_REGS_VALID 4u

static const char *state(uint32_t pg, uint32_t clamp, uint32_t bit)
{
    int on = (pg & bit) != 0, clamped = (clamp & bit) != 0;
    if (!on) return clamped ? "OFF, clamped" : "OFF, clamp released (unusual)";
    return clamped ? "ON, clamped" : "ON, clamp released";
}

static const char *status_name(uint32_t s)
{
    static const char *n[] = { "ABSENT", "PARTIAL", "INVALID", "MAP_FAILED", "REGS_INVALID", "CAPTURED" };
    return s < 6 ? n[s] : "?";
}

static void report(FILE *f, const struct reply *r)
{
    const struct nvdec_info *n = &r->nvdec;
    const struct client_info *c = &r->clients;
    fprintf(f, "chipset=0x%x hidrev=0x%08x\n", r->base.chipset, n->hidrev);
    fprintf(f, "snapshot status=%s(%u) flags=0x%x resource_mask=0x%x map_status=0x%08x\n",
            status_name(n->status), n->status, n->flags, n->resource_mask, n->map_status);
    if (!(n->flags & QUERY_FLAG_BOOT_REGS_VALID)) {
        fprintf(f, "boot registers NOT captured: the values below are zero/invalid.\n");
        return;
    }
    fprintf(f, "powergate_status=0x%08x\nclamp_status=0x%08x\npwrgate_toggle=0x%08x\n",
            n->powergate_status, c->pmc_clamp_status, c->pmc_toggle);
    fprintf(f, "clock_y=0x%08x\nreset_y=0x%08x\n", n->clock_y, n->reset_y);
    fprintf(f, "nvdec_clock_source=0x%08x nvjpg_clock_source=0x%08x\n", n->nvdec_clock_source, n->nvjpg_clock_source);
    fprintf(f, "mc_flush=0x%08x mc_flush_status=0x%08x\n", c->mc_flush, c->mc_flush_status);
    fprintf(f, "smmu_config=0x%08x asid host1x=0x%08x nvdec=0x%08x nvjpg=0x%08x\n", n->smmu_config,
            n->smmu_host1x_asid, n->smmu_nvdec_asid, n->smmu_nvjpg_asid);
    fprintf(f, "NVDEC (bit25): %s\nNVJPG (bit26): %s\n",
            state(n->powergate_status, c->pmc_clamp_status, PG_NVDEC),
            state(n->powergate_status, c->pmc_clamp_status, PG_NVJPG));
    fprintf(f, "(Lite reference, measured: powergate=0x3ffecf4d clock_y=0x342 reset_y=0x0fe9d09d)\n");
}

#ifdef POWERSNAP_TEST
#include <assert.h>
int main(void)
{
    /* Lite measurement from NVDEC_INHERITED_POWER_20261116.json: both ON.
     * Clamp is not in that JSON; 0 (released) is what "ON" implies. */
    assert(strcmp(state(0x3ffecf4d, 0, PG_NVDEC), "ON, clamp released") == 0);
    assert(strcmp(state(0x3ffecf4d, 0, PG_NVJPG), "ON, clamp released") == 0);
    assert(strcmp(state(0, PG_NVDEC, PG_NVDEC), "OFF, clamped") == 0);
    assert(strcmp(state(PG_NVDEC, PG_NVDEC, PG_NVDEC), "ON, clamped") == 0);
    struct reply r; memset(&r, 0, sizeof r);
    r.base.chipset = 0x12b; r.nvdec.flags = 7; r.nvdec.status = 5; r.nvdec.powergate_status = 0x3ffecf4d;
    report(stdout, &r);
    return 0;
}
#else
#include <windows.h>
typedef struct { UINT hAdapter; LUID luid; ULONG sources; BOOL moveRegions; } KADAPTERINFO;
typedef struct { ULONG num; KADAPTERINFO *adapters; } KENUM2;
typedef struct { UINT hAdapter; int type; void *data; UINT size; } KQUERY;
typedef struct { UINT hAdapter; } KCLOSE;
typedef LONG (WINAPI *PFN_ENUM)(KENUM2 *);
typedef LONG (WINAPI *PFN_QUERY)(KQUERY *);
typedef LONG (WINAPI *PFN_CLOSE)(KCLOSE *);

int main(void)
{
    HMODULE gdi = LoadLibraryA("gdi32.dll");
    PFN_ENUM en = gdi ? (PFN_ENUM)(void *)GetProcAddress(gdi, "D3DKMTEnumAdapters2") : NULL;
    PFN_QUERY q = gdi ? (PFN_QUERY)(void *)GetProcAddress(gdi, "D3DKMTQueryAdapterInfo") : NULL;
    PFN_CLOSE cl = gdi ? (PFN_CLOSE)(void *)GetProcAddress(gdi, "D3DKMTCloseAdapter") : NULL;
    KENUM2 e = {0, NULL};
    KADAPTERINFO list[16];
    FILE *f = fopen("PowerSnapshot.txt", "w");
    int found = 0;
    ULONG i;
    if (!en || !q || !cl) { printf("D3DKMT entry points not found.\n"); return 2; }
    if (en(&e) != 0 || !e.num) { printf("No graphics adapters.\n"); return 3; }
    if (e.num > 16) e.num = 16;
    e.adapters = list;
    if (en(&e) != 0) { printf("EnumAdapters2 failed.\n"); return 3; }
    for (i = 0; i < e.num; ++i) {
        struct reply r;
        KQUERY k = {list[i].hAdapter, 0 /* KMTQAITYPE_UMDRIVERPRIVATE */, &r, sizeof r};
        KCLOSE c = {list[i].hAdapter};
        memset(&r, 0, sizeof r);
        LONG st = q(&k);
        if (st == 0 && r.base.version == 1 && (r.base.chipset == 0x12b || r.base.chipset == 0x12e)) {
            report(stdout, &r);
            if (f) report(f, &r);
            found = 1;
        } else if (st != 0) {
            printf("adapter %lu: query 0x%08lx (not a TegraGpu adapter, or no snapshot)\n",
                   (unsigned long)i, (unsigned long)st);
        }
        cl(&c);
    }
    if (!found) printf("TegraGpu adapter not found. Is the driver started (no yellow mark)?\n");
    if (f) fclose(f);
    printf("\nSaved to PowerSnapshot.txt\n");
    return found ? 0 : 1;
}
#endif
