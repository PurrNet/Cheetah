// Systems that mark the rows their first test lets through, over 256 kinds of entity (many_kinds.purr): each comes to
// what its twin does, which marks nothing, and on threads to what it does on one, tick by tick.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_MANY_KINDS_THREADS
#include "purr/platform.h"
#endif

#define TICKS 24
#define MANY_KINDS_HASH UINT64_C(0xe34c700a42e85c4a) // After them, the same on every platform, in every build but a debugger's

// A pool that's one thread saying it has eight: a round runs its work as thread 1 first, which takes every task there
// is, and then as the caller's
static uint32_t rounds;

static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    rounds++;
    work(context, 1);
    work(context, 0);
}

static bool same_bytes(const purr_world *a, const purr_world *b)
{
    const uint32_t na = purr_world_pack(a, NULL, 0), nb = purr_world_pack(b, NULL, 0);
    uint8_t *x = malloc(na), *y = malloc(nb);
    const bool same = x && y && na && na == nb && purr_world_pack(a, x, na) == na && purr_world_pack(b, y, nb) == nb && memcmp(x, y, na) == 0;
    free(x);
    free(y);
    return same;
}

static bool as_twins(const purr_world *w)
{
    return w->Log.wrong == 0 && w->Log.marked == w->Log.marked_twin && w->Log.woke == w->Log.woke_twin
        && memcmp(&w->Log.total, &w->Log.total_twin, sizeof w->Log.total) == 0;
}

static void on_threads(const purr_jobs *jobs, const uint64_t hash)
{
    static purr_world one, many, kept;
    purr_world_init(&one, 1.0f);
    purr_world_init(&many, 1.0f);
    for (int i = 0; i < TICKS; i++) {
        purr_world_copy(&kept, &many); // Its pages are shared every tick, as a session's are
        purr_world_tick(&one);
        purr_world_tick_on(&many, jobs);
        PURR_CHECK(as_twins(&one) && as_twins(&many));
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
        PURR_CHECK(same_bytes(&one, &many));
    }
    // Everything happened: half of them with work at once, and units gone and come
    PURR_CHECK(one.Log.count > 3 * 3000 / 2 && one.Log.gone > 100 && one.Log.woke != 0 && one.Log.total != 0.0f);
    if (purr_world_hash(&one) != hash) printf("    hash 0x%016llx\n", (unsigned long long)purr_world_hash(&one));
    PURR_CHECK(purr_world_hash(&one) == hash);
    purr_world_free(&kept);
    purr_world_free(&many);
    purr_world_free(&one);
}

PURR_TEST(many_kinds_mark_as_their_twins_go)
{
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    rounds = 0;
    on_threads(&fake, MANY_KINDS_HASH);
    PURR_CHECK(rounds >= (uint32_t)TICKS); // Every tick went to threads (purr_test_parallel_work)
}

#ifdef PURR_MANY_KINDS_THREADS
PURR_TEST(many_kinds_on_the_pool_are_one_threads)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (pool && pool->threads > 1u) on_threads(pool, MANY_KINDS_HASH);
}
#endif
