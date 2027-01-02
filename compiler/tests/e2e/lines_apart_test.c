#include "game.h"
#include "purr_test.h"

PURR_TEST(lines_apart)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    const Seen *const got = &world.Seen;
    PURR_CHECK(got->got0 == 104 && got->got1 == 829);
    PURR_CHECK(got->got2 == 2 && got->got3 == 112 && got->got4 == 32 && got->got5 == 3);
    PURR_CHECK(got->got6 == 29 && got->got7 == 26 && got->got8 == 7);
    PURR_CHECK(got->got9 == 38 && got->got10 == 377);
    purr_world_free(&world);
}
