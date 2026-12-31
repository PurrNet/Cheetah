// A view's loop on many threads reads fields that have another object than the tick before (objects_glide_threads.purr): it
// gets what one thread does, whichever of them makes what such a field shows on its way
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_OBJECTS_THREADS
#include "purr/platform.h"
#endif

// A pool that's one thread saying it has eight: the last takes every task there is
static uint32_t rounds;
static void last_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    rounds++;
    for (uint32_t thread = 8u; thread--;) work(context, thread);
}

static void frame(const purr_jobs *jobs, const purr_world *now, const purr_world *was, const purr_world *verified, const purr_world *before,
                  purr_local *local, purr_views *views)
{
    const purr_jobs *const were = purr_loops_enter(jobs);
    purr_frame(now, was, 0.25f, verified, before, 0.5f, local, views);
    purr_loops_leave(were);
}

static void compare(const purr_jobs *jobs)
{
    static purr_world was, now;
    static purr_local one, many;
    static purr_views one_views, many_views;
    memset(&one_views, 0, sizeof one_views);
    memset(&many_views, 0, sizeof many_views);
    purr_world_init(&now, 1.0f / 30.0f);
    purr_local_init(&one);
    purr_local_init(&many);
    purr_world_tick(&now);
    int32_t last = 0;
    for (int t = 0; t < 12; t++) {
        purr_world_copy(&was, &now);
        purr_world_tick(&now);
        frame(jobs, &now, &was, &now, &was, &many, &many_views);
        frame(NULL, &now, &was, &now, &was, &one, &one_views);
        PURR_CHECK(many.Seen.count == 3000 && many.Seen.differ == 0 && one.Seen.differ == 0 && one.Seen.sum == many.Seen.sum);
        PURR_CHECK(one.Seen.sum != last);
        last = one.Seen.sum;
        purr_world_free(&was);
    }
    purr_local_free(&one);
    purr_local_free(&many);
    purr_world_free(&now);
}

PURR_TEST(objects_glide_on_threads_as_on_one)
{
    const purr_jobs fake = {.threads = 8u, .run = last_first};
    rounds = 0;
    compare(&fake);
    PURR_CHECK(rounds == 12u);
    PURR_CHECK(!purr_glides && purr_scratch_mark() == 0);
}

#ifdef PURR_OBJECTS_THREADS
PURR_TEST(objects_glide_on_the_pool_as_on_one)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    for (int attempt = 0; attempt < 8; attempt++) compare(pool);
}
#endif
