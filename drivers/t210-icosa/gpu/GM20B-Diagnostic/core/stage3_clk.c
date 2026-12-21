/* SPDX-License-Identifier: MIT */
#include "gm20b.h"

/* Without USE_PLL the GPU stays on its reference/bypass clock, which is enough for the priv ring
 * (GpuPing "ring" mode, Erista). GPCPLL programming is not ported: see TegraGpu platform/t210_clock.c. */
int gm20b_s3_init(struct gm20b *g)
{
	if (g->cfg.flags & GM20B_CF_USE_PLL)
		return GM20B_E_NOTIMPL;
	gm20b_j(g, J_S3_BYPASS, 0, 0);
	return GM20B_OK;
}

void gm20b_s3_fini(struct gm20b *g)
{
	(void)g;
}
