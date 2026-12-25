// A field, a local, a parameter, a function and an enum's member named with Purr's words (words_as_names.purr)

#include "game.h"
#include "purr_test.h"

PURR_TEST(what_is_named_with_the_languages_words_works_as_anything_else)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Board.component == 72); // (0 + 3 + 4) * 10 + 2
    PURR_CHECK(world.Board.pair.if_ == 11 && world.Board.pair.else_ == 6);
    PURR_CHECK(world.Board.system == 15 && world.Board.fail == 3 && world.Board.this_ == 1);
    PURR_CHECK(world.Board.gait == Gait_parallel && world.Board.checks == 1);
    purr_world_free(&world);
}
