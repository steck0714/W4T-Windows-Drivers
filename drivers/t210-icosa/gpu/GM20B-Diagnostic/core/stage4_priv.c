/* SPDX-License-Identifier: MIT */

/* Stage 4 (first part): priv ring bring-up. Register sequence of gk20a_privring_init_privring_ring()
 * (Linux nouveau, MIT), as run on an Erista console by GpuPing clean/gpuping/privring.c.
 * Fuses, FB, L2 and the top table are not ported yet. */
#include "gm20b.h"

int gm20b_s4_init(struct gm20b *g)
{
	u32 status, t0;

	if (g->cfg.flags & GM20B_CF_DIAG_ONLY) {
		gm20b_j(g, J_S4_DIAG_ONLY, GRD(g, 0x120058), GRD(g, 0x000200));
		return GM20B_OK;
	}
	/* never reset the ring of a GPU that stage 1 found already running: it has another owner */
	if (!(g->s1.did & GM20B_S1_DID_UNRST)) {
		gm20b_j(g, J_S4_NOT_OURS, g->s1.did, 0);
		return GM20B_E_STATE;
	}
	GM20B_STEP(g, J_S4_RING_INIT, 0, 0);
	GWR(g, 0x137250, GRD(g, 0x137250) & ~0x3fu);
	GWR(g, 0x000200, GRD(g, 0x000200) & ~0x20u);
	gm20b_udelay(g, 20);
	GWR(g, 0x000200, GRD(g, 0x000200) | 0x20u);
	GWR(g, 0x12004c, 0x4);
	GWR(g, 0x122204, 0x2);
	(void)GRD(g, 0x122204);
	GWR(g, 0x122354, 0x800);       /* longer clock timeouts */
	GWR(g, 0x128328, 0x800);
	GWR(g, 0x124320, 0x800);
	gm20b_udelay(g, 100);

	status = GRD(g, 0x120058);
	GM20B_STEP(g, J_S4_RING_STATUS, status, 0);
	if (status)
		return GM20B_E_HW;
	t0 = GRD(g, 0x009400);
	gm20b_udelay(g, 1000);
	gm20b_j(g, J_S4_PTIMER, GRD(g, 0x009400) - t0, 0);
	return GM20B_OK;
}

void gm20b_s4_fini(struct gm20b *g)
{
	(void)g;   /* stage 1 puts the whole GPU back into reset */
}
