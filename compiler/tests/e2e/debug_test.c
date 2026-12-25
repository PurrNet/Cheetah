#include "game.h"
#include "purr_test.h"

static purr_world world;

// Logs go to stderr and assertions that hold do nothing: the world is the same
// as it would be without them, tick for tick.
PURR_TEST(debug_output_changes_nothing)
{
    purr_world_init(&world, 1.0f);
    const purr_entity counter = purr_entity_in_slot(&world.entities, 1);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    PURR_CHECK(purr_get_Counter(&world, counter).value == 16);
    purr_world_free(&world);
}
