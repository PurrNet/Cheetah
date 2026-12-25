#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// Spawned: spawned.purr says what each handler does.

static purr_world world;

static void tick_until_made(purr_world *w)
{
    for (int i = 0; i < 8 && !w->Log.madeAt; i++) purr_world_tick(w);
}

PURR_TEST(spawned_runs_after_every_early_spawned_of_those_made_with_it)
{
    purr_world_init(&world, 1.0f);
    // The three pieces' EarlySpawned (1, 2, 3), then their Spawned (4, 5, 6): none started before all woke
    PURR_CHECK(world.Log.order == 123456);
    // ...and each found all three Ready, which the EarlySpawned handlers recorded and the run applied first
    PURR_CHECK(world.Log.sawReady == 3);
    PURR_CHECK(world.commands.count == 0);
    purr_world_free(&world);
}

PURR_TEST(spawned_is_matched_to_what_the_entity_is_then)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Log.tagged == 1); // The second piece, tagged by its own EarlySpawned
    PURR_CHECK(world.Log.gone == 0);   // The doomed one was destroyed by its EarlySpawned: no Spawned
    purr_world_free(&world);
}

PURR_TEST(spawned_of_what_a_spawned_makes_comes_once_the_queue_is_empty_again)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Log.childEarly == 1 && world.Log.childLate == 1);
    PURR_CHECK(world.Log.childOrder == 12);
    purr_world_free(&world);
}

PURR_TEST(spawned_of_a_systems_spawn_runs_in_the_tick_that_makes_it)
{
    purr_world_init(&world, 1.0f);
    tick_until_made(&world);
    PURR_REQUIRE(world.Log.madeAt != 0);
    PURR_CHECK(world.Log.made == 1);
    PURR_CHECK(world.Log.madeTick == world.Log.madeAt);
    PURR_CHECK(world.commands.count == 0);
    purr_world_tick(&world);
    PURR_CHECK(world.Log.made == 1); // Once
    purr_world_free(&world);
}

// Nothing of Spawned is in the world between ticks: a copy, or one unpacked from its bytes, goes on to the same hash
PURR_TEST(spawned_leaves_nothing_in_a_snapshot)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    static purr_world copy;
    purr_world_copy(&copy, &world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes && purr_world_pack(&world, bytes, size) == size);
    static purr_world back;
    PURR_REQUIRE(purr_world_unpack(&back, bytes, size));
    free(bytes);
    tick_until_made(&world);
    tick_until_made(&copy);
    tick_until_made(&back);
    PURR_CHECK(world.Log.made == 1 && copy.Log.made == 1 && back.Log.made == 1);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    PURR_CHECK(purr_world_hash(&back) == purr_world_hash(&world));
    purr_world_free(&back);
    purr_world_free(&copy);
    purr_world_free(&world);
}

// A local handler hears the match's Spawned from this machine's run of the tick, after its EarlySpawned, as the
// entity is once its setup is done
PURR_TEST(spawned_is_heard_by_local_handlers_after_early_spawned)
{
    purr_world_init(&world, 1.0f);
    static purr_local local;
    purr_local_init(&local);
    static purr_views views;
    purr_event_log events = {0};
    for (int i = 0; i < 8 && !world.Log.madeAt; i++) purr_world_tick_events(&world, NULL, &events);
    PURR_REQUIRE(world.Log.madeAt != 0);
    purr_local_events(&local, &events);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Frames.heard == 12);
    PURR_CHECK(local.Frames.heardN == 7);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
}

PURR_TEST(spawned_runs_in_the_local_world)
{
    purr_world_init(&world, 1.0f);
    static purr_local local;
    purr_local_init(&local);
    static purr_views views;
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    // A spark behind each of the three pieces: each one's EarlySpawned (1), then each one's Spawned (2)
    PURR_CHECK(local.Frames.order == 111222);
    purr_local_free(&local);
    purr_world_free(&world);
}
