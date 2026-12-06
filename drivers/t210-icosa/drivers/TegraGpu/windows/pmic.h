/* SPDX-License-Identifier: MIT */
#ifndef TEGRA_GPU_PMIC_H
#define TEGRA_GPU_PMIC_H
#include <stdint.h>
/* Erista: the GPU rail (MAX77621 0x1C) and its EN pin (MAX77620 0x3C GPIO6)
 * are reached directly through ACPI I2C5 connection resources over the SPB
 * Resource Hub. There is no SwitchFan bridge on Erista. The request struct is
 * kept so the shared worker/diagnostic code keeps its ABI. QUERY_* codes are
 * answered locally by platform_io.c.
 */
#define TG_GPU_IOCTL_PMIC 0x00222410u
#define TG_GPU_PMIC_QUERY_ADDRESS 0x100u
#define TG_GPU_PMIC_QUERY_PLLP    0x101u
#define TG_GPU_PMIC_QUERY_TEMP    0x102u
struct tg_gpu_pmic_request {
    uint32_t address;
    uint32_t reg;
    uint32_t write;
    uint32_t value;
};
/* Rail/DP claim codes shared with dock.c. Erista has no SwitchFan provider, so these are never answered by a bridge;
 * the dock code only needs the constants. */
/* DP rail extension codes (SwitchFan WinX Common/SwitchFan/dp_rail.h); never address SwBatt's direct-I2C protocol. */
#define TG_GPU_PMIC_DP_QUERY          0x110u
#define TG_GPU_PMIC_DP_CLAIM          0x111u
#define TG_GPU_PMIC_DP_ENABLE         0x112u
#define TG_GPU_PMIC_DP_RELEASE        0x113u
#define TG_GPU_PMIC_DP_SHARED_READ    0x114u
#define TG_GPU_PMIC_DP_SHARED_LEVEL2  0x115u
#define TG_GPU_DP_MAGIC               0x4450524cu
#define TG_GPU_DP_ABI                 0x00010001u
#define TG_GPU_DP_SHARED_IO           8u
#define TG_GPU_LIVE_COUNTER_ABI       0x00020001u
#define TG_GPU_EMC_VOTE_ABI           0x00010001u

/* Cross-instance / cross-reload rail ownership & handoff protocol (V7-01, A05):
 * - QUERY_ADDRESS with address == TG_GPU_RAIL_QUERY_MAGIC returns PmicAddress in
 *   value, TG_GPU_RAIL_STATE_ACK | flags in address, and (claim_seq<<16)|claim_token
 *   in write when serviced by a token-aware SwitchFan provider.
 * - CLAIM_RAIL with non-zero address (1..0xffff) assigns a monotonic 16-bit
 *   claim_token in SwitchFan and returns TG_GPU_RAIL_STATE_ACK | claim_token in address.
 * - RELEASE_RAIL encodes (claim_token<<16) | ((enable<<8)|vout) in value when
 *   talking to a token-aware provider; SwitchFan rejects mismatched tokens.
 * - REPORT_GPU_STATUS with (address & TG_GPU_RAIL_HANDOFF_MASK) == TG_GPU_RAIL_HANDOFF_MAGIC
 *   records/updates unresolved rail handoff ((claim_token<<16)|flags) across KMD unload. */
#define TG_GPU_RAIL_QUERY_MAGIC       0x5241494Cu
#define TG_GPU_RAIL_HANDOFF_MAGIC     0x52484f00u
#define TG_GPU_RAIL_HANDOFF_MASK      0xffffff00u
#define TG_GPU_RAIL_STATE_ACK         0x80000000u
#define TG_GPU_RAIL_STATE_CLAIMED     0x00000001u
#define TG_GPU_RAIL_STATE_HANDOFF     0x00000002u
#define TG_GPU_RAIL_STATE_ISOLATED    0x00000004u
#endif
