#include <inttypes.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

// loop_cells.purr, built with a loop's cell read once where it can be, and with every read as it's written: both must
// count what the lines say, and give the same worlds (purrc_loop_cells_same).

static purr_world world;

PURR_TEST(each_loop_goes_by_the_cell_as_it_stands)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 8; i++) {
        purr_world_tick(&world);
        const Told *t = &world.Told;
        PURR_CHECK(t->once == 10 + (20 + 21) + (30 + 31 + 32) + (40 + 41 + 42 + 43) + (50 + 51 + 52 + 53 + 54));
        PURR_CHECK(t->other == 51 + 52 + 53 + 54 + 55);
        PURR_CHECK(t->sides == 6 + 500);
        PURR_CHECK(t->grown == 5);
        PURR_CHECK(t->walked == 3);
        PURR_CHECK(t->named == 1 + 2 + 5 + 4 + 5);
        PURR_CHECK(t->own == 6);
        PURR_CHECK(t->called == 7);
        PURR_CHECK(t->put == 4);
        PURR_CHECK(t->whole == 2);
        PURR_CHECK(t->local == 3 + 50);
        printf("loopcells %d %016" PRIx64 "\n", i, purr_world_hash(&world));
    }
    purr_world_free(&world);
}
