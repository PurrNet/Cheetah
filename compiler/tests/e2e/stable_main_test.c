#include "game.h"
#include "purr_test.h"
PURR_TEST(stable_main_can_restart_within_its_initial_identity_clock)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    PURR_CHECK(world.Reset.starts == 2);
    PURR_CHECK(world.purr_identity_clock == 1 && world.purr_main_occurrence == 2);
    PURR_CHECK(purr_world_entity_count(&world) == 1);
    purr_world_tick(&world);
    PURR_CHECK(world.purr_identity_clock == 2 && world.purr_main_occurrence == 0);
    PURR_CHECK(world.Reset.starts == 2 && purr_world_entity_count(&world) == 1);
    purr_world_free(&world);
}
