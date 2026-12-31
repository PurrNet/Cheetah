// objects_indexed.purr with its loops' indexes (IXTEST_INDEXED) and without: each prints what the match and one player's part
// of it came to, tick by tick, as `objectloops` lines, which purrc_objects_indexed_same compares.

#include <inttypes.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

#ifdef IXTEST_INDEXED
extern uint64_t purr_index_stats[7]; // (PURR_INDEX_STATS)
#endif

PURR_TEST(objects_indexed_loops_make_what_plain_ones_do)
{
    static purr_world world;
    purr_world_init(&world, 0.05f);
    for (int tick = 0; tick < 24; tick++) {
        purr_world_tick(&world);
        printf("objectloops %d %016" PRIx64 " %016" PRIx64 " %016" PRIx64 "\n", tick, purr_world_hash(&world),
               purr_game_api.client_hash(&world, purr_player_from_index(0)), purr_game_api.client_hash(&world, purr_player_from_index(1)));
    }
    // Seers found some both ways, and events brought rows new objects
    int near = 0, same = 0, heard = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e)) continue;
        if (purr_has_Seer(&world, e)) {
            near += purr_get_Seer(&world, e).near > 0;
            same += purr_get_Seer(&world, e).sum > 0;
        }
        if (purr_has_Body(&world, e)) heard += purr_get_Body(&world, e).heard > 0;
    }
    PURR_CHECK(near == 6);
    PURR_CHECK(same == 6);
    PURR_CHECK(heard > 0);
#ifdef IXTEST_INDEXED
    PURR_CHECK(purr_index_stats[1] > 0); // Its loops go by indexes, which take in what changed
    PURR_CHECK(purr_index_stats[2] > 1);
#endif
    purr_world_free(&world);
}
