#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static bool said(const purr_text t, const char *want)
{
    const purr_str s = purr_text_read(&world.heap, t);
    return (size_t)s.bytes == strlen(want) && memcmp(s.ptr, want, (size_t)s.bytes) == 0;
}

static uint32_t task_count(void)
{
    return world.purr_tasks_handler_Countdown.count + world.purr_tasks_function_Dash.count
         + world.purr_tasks_function_Chain.count;
}

PURR_TEST(tasks_a_handler_waits_a_tick_at_a_time)
{
    purr_world_init(&world, 0.1f);
    // It started as Main loaded, and waits for the next tick
    PURR_CHECK(world.Log.countdown == 3);
    PURR_CHECK(world.purr_tasks_handler_Countdown.count == 1);
    ticks(1); // Tick 0, the one Main loaded in
    PURR_CHECK(world.Log.countdown == 3);
    ticks(1);
    PURR_CHECK(world.Log.countdown == 2);
    ticks(1);
    PURR_CHECK(world.Log.countdown == 1);
    PURR_CHECK(world.Log.counted == 0);
    ticks(1);
    PURR_CHECK(world.Log.countdown == 0);
    PURR_CHECK(world.Log.counted == 1);
    PURR_CHECK(world.purr_tasks_handler_Countdown.count == 0);
}

PURR_TEST(tasks_get_their_component_again_after_waiting)
{
    purr_world_init(&world, 0.1f);
    ticks(1); // StartDash starts it: 10 at once
    const Body body = PURR_AT(&world, arch0_Body, Body, 0);
    PURR_CHECK(body.speed == 10.0f);
    PURR_CHECK(world.purr_tasks_function_Dash.count == 1);
    ticks(1);
    PURR_CHECK(PURR_AT(&world, arch0_Body, Body, 0).speed == 10.0f);
    ticks(1); // Two ticks after it started
    PURR_CHECK(PURR_AT(&world, arch0_Body, Body, 0).speed == 1.0f);
    PURR_CHECK(PURR_AT(&world, arch0_Body, Body, 0).dashes == 1);
    PURR_CHECK(world.purr_tasks_function_Dash.count == 0);
}

PURR_TEST(tasks_await_values_and_errors)
{
    purr_world_init(&world, 0.1f);
    ticks(1); // Chain starts, and Doubled(3) waits a tick
    PURR_CHECK(world.purr_tasks_function_Chain.count == 1);
    ticks(2); // 6, then 13
    PURR_CHECK(world.Log.doubled == 13);
    PURR_CHECK(said(world.Log.said, ""));
    ticks(5); // Half a second: 5 ticks of 0.1
    PURR_CHECK(said(world.Log.said, "hi ana"));
    PURR_CHECK(world.Log.failures == 1); // Greet("") failed at once
    ticks(3); // A tick per name
    PURR_CHECK(said(world.Log.trail, "xyz"));
    PURR_CHECK(world.purr_tasks_function_Chain.count == 0);
    PURR_CHECK(task_count() == 0);
}

PURR_TEST(tasks_wait_in_snapshots_and_go_on_the_same)
{
    purr_world_init(&world, 0.1f);
    ticks(3);
    static purr_world snapshot;
    purr_world_copy(&snapshot, &world);
    PURR_CHECK(purr_world_hash(&snapshot) == purr_world_hash(&world));
    ticks(10);
    const uint64_t later = purr_world_hash(&world);
    // The snapshot's tasks go on the same way
    for (int i = 0; i < 10; i++) purr_world_tick(&snapshot);
    PURR_CHECK(purr_world_hash(&snapshot) == later);
    PURR_CHECK(said(world.Log.trail, "xyz"));
    purr_world_free(&snapshot);
}

PURR_TEST(tasks_end_with_their_owner)
{
    purr_world_init(&world, 0.1f);
    ticks(1);
    PURR_CHECK(world.purr_tasks_function_Linger.count == 1);
    ticks(3); // Destroyed at its third tick
    PURR_CHECK(world.purr_tasks_function_Linger.count == 0);
    ticks(10);
    PURR_CHECK(world.Lingered.times == 0);
}

PURR_TEST(tasks_wait_in_a_packed_world)
{
    purr_world_init(&world, 0.1f);
    ticks(4);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    static purr_world copy;
    PURR_REQUIRE(purr_world_unpack(&copy, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    ticks(10);
    for (int i = 0; i < 10; i++) purr_world_tick(&copy);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    purr_world_free(&copy);
}
