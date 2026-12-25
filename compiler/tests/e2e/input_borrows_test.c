#include "game.h"
#include "purr_test.h"

PURR_TEST(input_borrows_keep_edges_through_helpers_methods_actions_sort_and_parallel_steps)
{
    purr_world world = {0}, snapshot = {0}, replay = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    const Controls press = {.jump = true, .buttons = {.fire = true}, .amount = 7};
    purr_world_set_server_input(&world, press);
    purr_world_copy(&snapshot, &world);
    const uint64_t before = purr_world_hash(&snapshot);
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.downs == 1 && world.Seen.ups == 0);
    PURR_CHECK(world.Seen.fires == 1 && world.Seen.releases == 0);
    PURR_CHECK(world.Seen.amount == 21 && world.Seen.paired == 77);
    PURR_CHECK(world.Seen.sorted == 3 && world.Seen.actions == 1 && world.Seen.parallelTotal == 28);
    PURR_CHECK(world.Seen.events == 1);
    PURR_CHECK(world.Seen.formatted);
    PURR_CHECK(world.Seen.calls == 2 && world.Seen.ordered == 809);
    PURR_CHECK(purr_world_hash(&snapshot) == before);
    purr_world_copy(&replay, &snapshot);
    purr_world_tick(&replay);
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&replay));
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.downs == 1 && world.Seen.fires == 1 && world.Seen.actions == 1);
    PURR_CHECK(world.Seen.sorted == 1 && world.Seen.parallelTotal == 0 && world.Seen.events == 1);
    purr_world_set_server_input(&world, (Controls){0});
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.ups == 1 && world.Seen.releases == 1);
    PURR_CHECK(world.Seen.amount == 0 && world.Seen.paired == 0);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&replay);
    purr_world_free(&snapshot);
    purr_world_free(&world);
}
