#include "game.h"
#include "purr_test.h"

PURR_TEST(owned_dense_dependency_cycles_select_all_producers_only)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    const purr_player_id player = purr_player_from_index(0);
    // No owned root: none of the cyclic producers is selected.
    PURR_CHECK(purr_game_api.predict_far(&world, player, NULL));
    purr_world_tick(&world);
    PURR_CHECK(world.Shared.value == 0 && world.Unrelated.calls == 0);
    purr_world_player_joined(&world, player);
    purr_world_tick(&world); // Joined handlers run at tick end.
    PURR_CHECK(world.Shared.value == 80 && world.Unrelated.calls == 1);
    for (int tick = 1; tick <= 100; tick++) {
        PURR_CHECK(purr_game_api.predict_far(&world, player, NULL));
        purr_world_tick(&world);
        PURR_CHECK(world.Shared.value == (tick + 1) * 80);
        PURR_CHECK(world.Unrelated.calls == 1);
    }
    // The prediction flag resets: confirmed execution still runs everything.
    purr_world_tick(&world);
    PURR_CHECK(world.Shared.value == 8160 && world.Unrelated.calls == 2);
    purr_world_free(&world);
}
