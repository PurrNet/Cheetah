#include "game.h"
#include "purr_test.h"

// A `Sort` with a comparison block, and a parallel loop, in a system or a view that also takes a query
// (`query (Racer racer) racers`). The block and the loop's step are functions of their own, given the parameters
// of the code around them; a query among those is no C value and must not be named in the generated C.

static purr_world world;
static purr_local local;
static purr_views views;

// Main occupies slot 0; these are Setup's spawn handles.
static purr_entity THREE;
static purr_entity NINE;
static purr_entity ONE;
static purr_entity FIVE;

PURR_TEST(query_blocks_sort_and_loop_beside_a_query)
{
    purr_world_init(&world, 1.0f / 60.0f);
    THREE = purr_entity_in_slot(&world.entities, 1);
    NINE = purr_entity_in_slot(&world.entities, 2);
    ONE = purr_entity_in_slot(&world.entities, 3);
    FIVE = purr_entity_in_slot(&world.entities, 4);
    purr_world_tick(&world); // Setup's spawns come in at the end of this tick
    purr_world_tick(&world);
    PURR_CHECK(world.Board.racers == 4 && world.Board.first == 9 && world.Board.last == 1);
    PURR_CHECK(world.Board.doubledSum == 36);

    PURR_CHECK(purr_get_Racer(&world, NINE).place == 0 && purr_get_Racer(&world, NINE).nearest == 0);
    PURR_CHECK(purr_get_Racer(&world, FIVE).place == 1 && purr_get_Racer(&world, FIVE).nearest == 9);
    PURR_CHECK(purr_get_Racer(&world, THREE).place == 2 && purr_get_Racer(&world, THREE).nearest == 5);
    PURR_CHECK(purr_get_Racer(&world, ONE).place == 3 && purr_get_Racer(&world, ONE).nearest == 3);

    purr_local_init(&local);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Displayed.count == 4 && local.Displayed.lowest == 1 && local.Displayed.highest == 9);

    purr_local_free(&local);
    purr_world_free(&world);
}
