/* SPDX-License-Identifier: GPL-2.0-only
 * GpuPing core: wake the Tegra210 GPU, read NV_PMC BOOT_0, put everything back. No firmware blobs.
 * No OS or UEFI dependency: the caller supplies register, I2C, delay and log functions. See ../PROVENANCE-ja.md. */
#ifndef GPUPING_H
#define GPUPING_H
#include <stdint.h>

typedef struct { volatile uint32_t *p; uint64_t addr; } gp_page;   /* 64 KiB aligned RAM of our own */

typedef struct gp_io {
    void *ctx;
    uint32_t (*read32)(void *ctx, uint32_t addr);
    void (*write32)(void *ctx, uint32_t addr, uint32_t value);
    int (*i2c_read)(void *ctx, uint8_t dev, uint8_t reg, uint8_t *value);   /* 0 = ok */
    int (*i2c_write)(void *ctx, uint8_t dev, uint8_t reg, uint8_t value);   /* 0 = ok */
    void (*delay_us)(void *ctx, uint32_t us);
    void (*log)(void *ctx, const char *msg, uint32_t value);   /* called BEFORE each risky step */
    volatile uint32_t *test_page;   /* survey: 64 KiB aligned RAM filled by the caller and cleaned to DRAM, or NULL */
    uint64_t test_page_addr;        /* its physical address */
    void (*page_sync)(void *ctx);   /* clean + invalidate the CPU cache for the test page */
    uint64_t (*ticks)(void *ctx);   /* ARM generic timer count, or NULL */
    uint32_t tick_hz;               /* its frequency */
    volatile uint32_t *low_page;    /* mc: like test_page but below 4 GiB, or NULL */
    uint64_t low_page_addr;
    const gp_page *pages;           /* pramin: the pages to try, or NULL */
    int npages;
    void (*sync)(void *ctx, volatile uint32_t *p);   /* pramin: clean + invalidate one 64 KiB page */
} gp_io;

typedef enum {
    GP_OK = 0,
    GP_CHECKS_PASSED,     /* dry run: nothing was changed */
    GP_WRONG_SOC,
    GP_NOT_IDLE,          /* GPU is not in reset + clamped: somebody else owns it */
    GP_CLOCK_OFF,         /* I2C5 controller clock is off */
    GP_PMIC_MISMATCH,     /* regulator does not look like what was measured on the console */
    GP_WRITE_FAILED,      /* a write did not read back */
    GP_NO_ANSWER,         /* BOOT_0 read back as all ones / zero */
    GP_RESTORE_FAILED,    /* power state could not be put back: power the console off */
    GP_FALCON_NO_RUN      /* power and BOOT_0 worked, but our program did not produce its answer */
} gp_result;

enum { GP_DRY = 0,       /* checks only */
       GP_GO = 1,        /* power on, read BOOT_0, power off */
       GP_INFO = 2,      /* GP_GO plus read-only inventory of the GPU */
       GP_FALCON = 3,    /* GP_INFO plus run our own program on the PMU Falcon */
       GP_DUMP = 4,      /* GP_FALCON plus log the hardware registers of the Falcons (no code memory) */
       GP_FECS = 5,      /* GP_INFO plus run our program on the graphics Falcons (FECS, GPCCS) */
       GP_RING = 6,      /* GP_FECS after initialising the GPU's internal register ring (privring.c) */
       GP_MMIO = 7,      /* ring init, then let FECS / GPCCS read and write GPU registers and record the results */
       GP_SURVEY = 8,
       GP_SOC = 9,     /* read-only look at the rendering-side SoC units (Host1x, display, DSI, MC, power gates, clocks); the GPU is not powered */  /* ring init, then read-only survey of PTIMER, PRI ring, PBUS, PFB, LTC, PFIFO, PBDMA, PGRAPH, GPC0 */
       GP_MC = 10,     /* ring init, then PRAMIN reads with the memory controller's error registers logged around each */
       GP_PMU = 11,
       GP_NV = 12,
       GP_PRAMIN = 13,
       GP_REPEAT = 14,
       GP_DMA = 15,     /* dma.c: GP_DMA_VIRT, then GP_DMA_PHYS, each with its own power cycle */
       GP_DMA_VIRT = 16, /* ring init, instance block on the PMU Falcon, 256 byte DMA each way through page tables */
       GP_DMA_PHYS = 17 };  /* the same with physical addresses */  /* GP_REPEAT_CYCLES times GP_GO in one boot; stops at the first cycle that is not OK */
#define GP_REPEAT_CYCLES 10    /* pmu.c: PMU Falcon DMA state right after power-on, nothing loaded */    /* nv: ring init, then single reads of registers the Linux nouveau driver uses on GM20B / GK20A */

/* pramin: ring init, then for each of io->pages read it through the PRAMIN window (non-coherent and coherent) and, only
 * if the GPU sees all 16 words, write 16 words the other way and read them with the CPU. */
void gp_privring_init(const gp_io *io);
void gp_pmu_state(const gp_io *io);
void gp_dma_test(const gp_io *io, int virt);
gp_result gp_run(const gp_io *io, int mode, uint32_t *boot0);
const char *gp_result_name(gp_result r);
#endif
