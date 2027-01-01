#include "game.h"
#include "purr_test.h"

PURR_TEST(components_have_the_names_of_what_the_store_does)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    purr_world_tick(&w);
    PURR_CHECK(w.Board.sum == 2 + 20 + 1);
    purr_world_tick(&w);
    PURR_CHECK(w.Board.sum == 3 + 30 + 2);
    purr_world_free(&w);
}
