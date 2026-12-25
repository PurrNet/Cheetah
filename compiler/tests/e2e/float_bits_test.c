#include "game.h"
#include "purr_test.h"

PURR_TEST(float_bitcasts_and_hashes_preserve_every_input_word)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Results.checks == 12);
    purr_world_free(&world);
}
