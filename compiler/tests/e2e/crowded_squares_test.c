#include <inttypes.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

// crowded_squares.purr, built with its loops' indexes and without: both must see every mouse once, and give the same
// worlds (purrc_crowded_squares_same).

static purr_world world;

PURR_TEST(a_crowd_in_one_square_leaves_the_next_ones_found)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int t = 0; t < 60; t++) {
        purr_world_tick(&world);
        int mice = 0, cats = 0;
        for (uint32_t i = 0; i < world.entities.next_unused; i++) mice += purr_has_Mouse(&world, purr_entity_in_slot(&world.entities, i));
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&world.entities, i);
            if (!purr_has_Cat(&world, e)) continue;
            const Cat cat = purr_get_Cat(&world, e);
            PURR_CHECK(cat.seen == cat.seenApart && (cat.seen > 0 || t == 0)); // They look from the tick after they came
            cats++;
        }
        PURR_CHECK(cats == 4 && mice > 300);
        printf("crowdedsquares %d %d %016" PRIx64 "\n", t, mice, purr_world_hash(&world));
    }
    purr_world_free(&world);
}
