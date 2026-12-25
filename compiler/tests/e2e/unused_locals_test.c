#include "game.h"
#include "purr_test.h"

static purr_world world;

// The Main scene is slot 0, and its Setup spawns the counter into slot 1.
static purr_entity COUNTER;

// A local nothing reads is a warning, not a change to the program: its value
// is still worked out, with what that does.
PURR_TEST(unused_locals_values_still_run)
{
    purr_world_init(&world, 0.5f);
    COUNTER = purr_entity_in_slot(&world.entities, 1);
    PURR_REQUIRE(purr_has_Counter(&world, COUNTER));
    PURR_CHECK(purr_world_entity_count(&world) == 2);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    const Counter c = purr_get_Counter(&world, COUNTER);
    PURR_CHECK(c.ticks == 3);
    PURR_CHECK(c.bumps == 3);                         // Bump ran each tick
    PURR_CHECK(c.position.x == 1.5f);                 // Moved by `move`
    PURR_CHECK(purr_world_entity_count(&world) == 5); // A spark a tick
    purr_world_free(&world);
}
