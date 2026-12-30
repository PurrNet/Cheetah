// Three hundred of each kind (seers.purr) look, feel and touch on the tick's threads: the world is one thread's.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "purr_test.h"
#include "seers.h"
#ifdef BOX3D_TEST_JOBS
#include "purr/jobs.h"
#include "purr/platform.h"
#endif

enum { TICKS = 60, ATTEMPTS = 4 };

#define DT (1.0f / 60.0f)

static uint64_t hashes[TICKS]; // One thread's, tick by tick

// How many of an owner's runs' heaps have handed anything out, past the first
static uint32_t runs_used(purr_world *w, const uint32_t where)
{
    uint32_t used = 0;
    for (uint32_t run = 1; run < PURR_HEAP_RUNS; run++) {
        used += purr_heaps_of(&w->heap, where >> PURR_WHERE_HEAP_SHIFT | run << PURR_HEAP_ID_BITS)->most != 0;
    }
    return used;
}

PURR_TEST(box3d_seers_have_a_heap_a_run)
{
    static purr_world w;
    purr_world_init(&w, DT);
    int64_t met = 0;
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        hashes[i] = purr_world_hash(&w);
        for (uint32_t k = 0; k < w.entities.next_unused; k++) {
            const purr_entity e = purr_entity_in_slot(&w.entities, k);
            if (purr_has_Seer(&w, e)) met += purr_get_Seer(&w, e).met;
        }
    }
    PURR_CHECK(met > (int64_t)300 * TICKS); // More than one post each
    PURR_CHECK(runs_used(&w, PURR_WHERE_Seer) == PURR_HEAP_RUNS - 1u);
    PURR_CHECK(runs_used(&w, PURR_WHERE_Feeler) == PURR_HEAP_RUNS - 1u);
    PURR_CHECK(runs_used(&w, PURR_WHERE_Toucher) == PURR_HEAP_RUNS - 1u);
    purr_world_free(&w);
}

#ifdef BOX3D_TEST_JOBS
PURR_TEST(box3d_seers_on_threads)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    static purr_world w, kept;
    for (int attempt = 0; attempt < ATTEMPTS; attempt++) {
        purr_world_init(&w, DT);
        for (int i = 0; i < TICKS; i++) {
            purr_world_copy(&kept, &w); // Its pages are shared every tick, as a session's are
            purr_world_tick_on(&w, pool);
            PURR_CHECK(purr_world_hash(&w) == hashes[i]);
        }
        purr_world_free(&kept);
        purr_world_free(&w);
    }
}
#endif
