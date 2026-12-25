// A class's [View, Native] (native_views.purr, as the C# lowering writes one): 100,000 boids whose view goes
// through them at once. The frame on one thread and on the platform's pool leave the same bits, and the test prints
// what a frame's views took each way.

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr/platform.h"
#include "purr/time.h"
#include "purr_test.h"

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

// A tick, then a frame's views timed, their loops handed `frame` as a host hands them its pool (purr/host.h)
static uint64_t step(run *r, const purr_jobs *frame)
{
    purr_world_copy(&r->before, &r->world);
    purr_world_tick(&r->world);
    purr_views_begin(&r->views, &r->devices);
    const uint64_t from = purr_time_now_ns();
    const purr_jobs *const were = purr_loops_enter(frame);
    purr_frame(&r->world, &r->before, 0.5f, NULL, NULL, 1.0f, &r->local, &r->views);
    purr_loops_leave(were);
    return purr_time_now_ns() - from;
}

PURR_TEST(native_views_on_the_pool_match_one_thread)
{
    const purr_jobs *pool = purr_platform_jobs();
    static run one, many;
    start(&one);
    start(&many);
    enum { FRAMES = 30 };
    uint64_t alone = 0, shared = 0;
    for (int i = 0; i < FRAMES; i++) {
        const uint64_t a = step(&one, NULL);
        const uint64_t b = step(&many, pool);
        if (i >= 5) { // After the first frames, which make the local fields' storage
            alone += a;
            shared += b;
        }
        PURR_CHECK(memcmp(&one.local.Seen.sum, &many.local.Seen.sum, sizeof one.local.Seen.sum) == 0);
    }
    PURR_CHECK(one.local.Seen.frames == FRAMES && many.local.Seen.frames == FRAMES);
    PURR_CHECK(one.local.Seen.sum.x != 0.0f);
    const double frames = FRAMES - 5;
    printf("    100000 boids, a frame's views: %.3f ms on one thread, %.3f ms on the pool's %u threads\n",
           (double)alone / frames / 1e6, (double)shared / frames / 1e6, pool ? (unsigned)pool->threads : 1u);
    stop(&many);
    stop(&one);
}
