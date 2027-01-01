#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_hidden_fails)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.given == 67 && world.Seen.failed == 4);
    PURR_CHECK(world.Seen.made == 8 && world.Seen.apart == 4);
    purr_world_free(&world);
}
