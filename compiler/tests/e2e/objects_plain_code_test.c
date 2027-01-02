#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_plain_code)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    const Saw *const saw = &world.Saw;
    PURR_CHECK(saw->wrong == 0); // (The first wrong one's number)
    PURR_CHECK(saw->right == 18);
    purr_world_free(&world);
}
