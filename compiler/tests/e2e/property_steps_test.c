#include "game.h"
#include "purr_test.h"

static purr_world world;

// A property's ++ and -- whose value is used (property_steps.purr): each tick holds what the same code on a field gives
PURR_TEST(a_propertys_step_changes_what_a_fields_does)
{
    purr_world_init(&world, 1.0f / 30.0f);
    int told = 0;
    for (int tick = 1; tick <= 20; tick++) {
        purr_world_tick(&world);
        told += tick;
        PURR_CHECK(world.Said.ticks == tick);
        PURR_CHECK(world.Said.wrong == 0);
        PURR_CHECK(world.Said.told == told);
        PURR_CHECK(world.ByField.r.turn == 3); // Each index once
        PURR_CHECK(world.ByField.r.four.at[2].stored == tick);
        PURR_CHECK(world.ByProperty.r.four.at[2].stored == tick);
        PURR_CHECK(world.ByProperty.r.four.at[1].stored == -tick);
    }
    purr_world_free(&world);
}
