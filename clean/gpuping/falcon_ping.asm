// SPDX-License-Identifier: GPL-2.0-only
// Our own test program for a Falcon v5: D[4] = D[0] + 0x57344321, then halt. No vendor firmware involved.
// Assemble: envyas -m falcon -V fuc5 falcon_ping.asm   (envytools, f102b82)
mov $r1 0x0
ld b32 $r2 D[$r1]
mov $r3 0x4321
sethi $r3 0x57340000
add b32 $r2 $r2 $r3
st b32 D[$r1 + 0x4] $r2
exit
