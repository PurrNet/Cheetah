#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;

static bool trail_is(const char *want)
{
    const purr_str s = purr_text_read(&world.heap, world.Log.trail);
    return (size_t)s.bytes == strlen(want) && memcmp(s.ptr, want, (size_t)s.bytes) == 0;
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

PURR_TEST(tasks_flow_wait_wherever_code_goes)
{
    purr_world_init(&world, 0.1f);
    ticks(2); // Tick 0 starts Flow; tick 1 goes on with what it kept
    PURR_CHECK(trail_is("ab31"));
    ticks(4); // Later(0) to Later(3), a tick each
    PURR_CHECK(world.Log.steps == 3);
    PURR_CHECK(world.Log.ands == 0);
    ticks(1);
    PURR_CHECK(world.Log.ands == 1);
    ticks(1);
    PURR_CHECK(world.Log.fallback == 42);
    ticks(4); // The for loop: its step and a switch wait
    PURR_CHECK(world.Log.sum == 12);
    ticks(2);
    PURR_CHECK(world.Log.failed == 1);
    ticks(2);
    PURR_CHECK(world.Log.sum == 17);
    ticks(1);
    PURR_CHECK(world.Log.failed == 2);
    ticks(1);
    PURR_CHECK(world.Log.either == 0);
    ticks(1); // Either's tenth of a second: one tick of 0.1
    PURR_CHECK(world.Log.either == 2);
    PURR_CHECK(trail_is("ab31|done"));
    PURR_CHECK(world.Log.children == 0); // The child it started waits on
    ticks(1);
    PURR_CHECK(world.Log.children == 1);
    PURR_CHECK(world.purr_tasks_function_Flow.count == 0 && world.purr_tasks_function_Child.count == 0);
    purr_world_free(&world);
}

PURR_TEST(tasks_flow_run_in_either_world)
{
    purr_local_init(&local);
    for (int i = 0; i < 2; i++) {
        purr_local_frame_time(&local, 0.05f);
#ifdef PURR_HAS_VIEW_CORRECTIONS
        purr_local_age_views(&local, 0.05f, 0.075f);
#endif
        purr_frame(NULL, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    }
    PURR_CHECK(local.Seen.either == -1);
    purr_local_frame_time(&local, 0.05f);
#ifdef PURR_HAS_VIEW_CORRECTIONS
    purr_local_age_views(&local, 0.05f, 0.075f);
#endif
    purr_frame(NULL, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Seen.either == 6);
    purr_local_free(&local);
}
