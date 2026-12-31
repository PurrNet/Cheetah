// A frame's parallel loops take the pool's threads, with what one thread
// gives (parallel_views.purr).

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_PARALLEL_VIEWS_THREADS
#include "purr/platform.h"
#endif

// A pool that's one thread saying it has two: a round runs its work on
// thread 1 first, which takes every task there is, and then on the caller's.
static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (*(uint32_t *)self)++;
    work(context, 1);
    work(context, 0);
}

typedef struct run {
    purr_world world, before;
    purr_local local;
    purr_views views;
    purr_devices devices;
} run;

static void start(run *r)
{
    memset(r, 0, sizeof *r);
    purr_world_init(&r->world, 1.0f / 60.0f);
    purr_local_init(&r->local);
}

static void stop(run *r)
{
    purr_local_free(&r->local);
    purr_world_free(&r->before);
    purr_world_free(&r->world);
}

// A tick, then a frame blended halfway from the tick before, its loops
// handed the pool as a host hands it (purr/host.h)
static void step(run *r, const purr_jobs *tick, const purr_jobs *frame)
{
    purr_world_copy(&r->before, &r->world);
    if (tick) purr_world_tick_on(&r->world, tick);
    else purr_world_tick(&r->world);
    purr_views_begin(&r->views, &r->devices);
    const purr_jobs *const were = purr_loops_enter(frame);
    purr_frame(&r->world, &r->before, 0.5f, NULL, NULL, 1.0f, &r->local, &r->views);
    purr_loops_leave(were);
}

static bool same(const run *a, const run *b)
{
    return purr_world_hash(&a->world) == purr_world_hash(&b->world)
        && memcmp(&a->local.Jobs.total, &b->local.Jobs.total, sizeof(float)) == 0
        && memcmp(&a->local.Jobs.fields, &b->local.Jobs.fields, sizeof(float)) == 0
        && memcmp(&a->local.Jobs.read, &b->local.Jobs.read, sizeof(float)) == 0;
}

PURR_TEST(parallel_view_loops_call_the_pool_in)
{
    static run one, two;
    start(&one);
    start(&two);
    uint32_t rounds = 0;
    const purr_jobs fake = {&rounds, 2u, second_first, NULL, NULL, NULL, NULL, NULL, false, NULL, NULL};
    for (int i = 0; i < 4; i++) {
        step(&one, NULL, NULL);
        const uint32_t before = rounds;
        step(&two, NULL, &fake); // The tick on one thread: every round is a view's loop
        // Collect's list and Pose's rows went to the pool; Scratch's steps read
        // a list its view made, and stayed
        PURR_CHECK(rounds == before + 2u);
        if (rounds != before + 2u) printf("    %u rounds\n", (unsigned)(rounds - before));
        PURR_CHECK(same(&one, &two));
    }
    PURR_CHECK(one.local.Jobs.total != 0.0f);
    PURR_CHECK(one.local.Jobs.frames == 4 && two.local.Jobs.frames == 4);
    PURR_CHECK(one.local.Jobs.wrong == 0 && two.local.Jobs.wrong == 0); // Every element a step changed kept it
    PURR_CHECK(purr_scratch_mark() == 0);
    stop(&two);
    stop(&one);
}

#ifdef PURR_PARALLEL_VIEWS_THREADS
PURR_TEST(parallel_view_loops_on_the_pool_match_one_thread)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    static run one, many;
    for (int attempt = 0; attempt < 5; attempt++) {
        start(&one);
        start(&many);
        for (int i = 0; i < 6; i++) {
            step(&one, NULL, NULL);
            step(&many, pool, pool);
            PURR_CHECK(same(&one, &many));
        }
        stop(&many);
        stop(&one);
    }
}
#endif
