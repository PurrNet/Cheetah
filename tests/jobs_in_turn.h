#pragma once

// A pool that's one thread: each of its threads works in turn, from the last, so the first to come has all there is to do.
//
//     static purr_jobs three = {.threads = 3u, .run = purr_jobs_in_turn};
//     three.self = &three;

#include "purr/jobs.h"
#include "purr/store.h"
#include "purr/text.h"

static void purr_jobs_in_turn(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    purr_store *const stores = purr_active_stores;
    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH], *const local = purr_world_heaps[PURR_IN_LOCAL];
    for (uint32_t thread = ((const purr_jobs *)self)->threads; thread-- > 0;) {
        purr_stores_use(thread ? NULL : stores); // What another thread has before it's handed anything
        if (thread) purr_text_use(NULL, NULL);
        else purr_text_use(match, local);
        const purr_jobs *const were = thread ? purr_loops_enter(NULL) : NULL;
        work(context, thread);
        if (thread) purr_loops_leave(were);
    }
}

// The next to run ticks on, by turns, `of` being any number: one thread, two, three, eight, or `pool`'s (NULL: it has none)
static inline const purr_jobs *purr_jobs_by_turns(const uint32_t of, const purr_jobs *pool)
{
    static purr_jobs made[3];
    static const uint32_t threads[3] = {2u, 3u, 8u};
    const uint32_t k = of % 5u;
    if (k > 3u || !k) return k ? pool : NULL;
    made[k - 1u] = (purr_jobs){.self = &made[k - 1u], .threads = threads[k - 1u], .run = purr_jobs_in_turn};
    return &made[k - 1u];
}
