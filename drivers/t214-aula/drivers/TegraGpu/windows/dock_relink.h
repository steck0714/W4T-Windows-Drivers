/* SPDX-License-Identifier: GPL-2.0-only
 * Bounded recovery for a trained DP link that later drops its lane status.
 * L4T retrains in that case (dp.c / dp_lt.c tegra_dp_lt_set_pending_evt);
 * here the dock retires and rediscovers the sink instead. The limit keeps a
 * flapping cable or adapter from cycling the display forever.
 */
#ifndef TG_DOCK_RELINK_H
#define TG_DOCK_RELINK_H
#include <stdbool.h>

#define TG_DOCK_RELINK_MAX 3u
/* Consecutive good 250 ms polls (about 60 s) that restore the allowance. */
#define TG_DOCK_RELINK_STABLE_POLLS 240u

struct tg_dock_relink { unsigned used, stable; };

static inline void tg_dock_relink_reset(struct tg_dock_relink *r)
{ r->used = r->stable = 0; }
static inline void tg_dock_relink_good(struct tg_dock_relink *r)
{ if (r->used && ++r->stable >= TG_DOCK_RELINK_STABLE_POLLS) tg_dock_relink_reset(r); }
static inline bool tg_dock_relink_take(struct tg_dock_relink *r)
{
    r->stable = 0;
    if (r->used >= TG_DOCK_RELINK_MAX) return false;
    ++r->used;
    return true;
}
#endif
