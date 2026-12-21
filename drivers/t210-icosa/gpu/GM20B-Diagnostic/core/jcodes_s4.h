/* SPDX-License-Identifier: MIT */
/* Journal codes for stage 4.  Range 0x4000-0x4fff. */
#define GM20B_JCODES_S4(X) \
	X(J_S4_DIAG_ONLY,   0x4001) /* a=ring status b=PMC_ENABLE, nothing written */ \
	X(J_S4_RING_INIT,   0x4002) /* STEP: about to write the priv ring */ \
	X(J_S4_RING_STATUS, 0x4003) /* a=0x120058 (0 = ok) */ \
	X(J_S4_PTIMER,      0x4004) /* a=TIME_0 delta over 1 ms (0 = not counting) */ \
	X(J_S4_NOT_OURS,    0x4005) /* GPU was already powered by someone else: ring not touched */
