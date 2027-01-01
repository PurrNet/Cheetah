#include "game.h"
#include "purr_test.h"

PURR_TEST(made_objects)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    const Seen *const seen = &world.Seen;
    PURR_CHECK(seen->first == 60 && seen->second == 63 && seen->items == 60 && seen->seeds == 3);
    PURR_CHECK(seen->alike == 3 && seen->apart == 6);
    purr_world_free(&world);
}
