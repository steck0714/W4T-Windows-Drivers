/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <stdio.h>
#include "../windows/dock_relink.h"
int main(void)
{
    struct tg_dock_relink r = {0};
    tg_dock_relink_good(&r);
    assert(!r.used && !r.stable);
    for (unsigned i = 0; i < TG_DOCK_RELINK_MAX; ++i) assert(tg_dock_relink_take(&r));
    assert(!tg_dock_relink_take(&r));
    /* One poll short of stable keeps the limit, and a new loss restarts the count. */
    for (unsigned i = 1; i < TG_DOCK_RELINK_STABLE_POLLS; ++i) tg_dock_relink_good(&r);
    assert(!tg_dock_relink_take(&r) && !r.stable);
    for (unsigned i = 0; i < TG_DOCK_RELINK_STABLE_POLLS; ++i) tg_dock_relink_good(&r);
    assert(!r.used && tg_dock_relink_take(&r));
    tg_dock_relink_reset(&r);
    assert(!r.used && !r.stable);
    puts("Dock relink: bounded retries, stable-link restore, reset PASS");
    return 0;
}
