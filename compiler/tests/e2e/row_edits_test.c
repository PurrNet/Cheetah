#include <string.h>

#include "game.h"
#include "purr_test.h"

// A copy of the world is kept through each tick, as a session keeps one: the first change to a row then moves its lanes to
// a page of the world's own, and a loop that still read the old place would go on from what was there before.
PURR_TEST(row_edits_are_the_same_wherever_they_are)
{
    static purr_world world, kept;
    memset(&world, 0, sizeof world);
    memset(&kept, 0, sizeof kept);
    purr_world_init(&world, 1.0f / 60.0f);
    for (int tick = 0; tick < 6; tick++) {
        purr_world_free(&kept);
        purr_world_copy(&kept, &world);
        const uint64_t before = purr_world_hash(&kept);
        purr_world_tick(&world);
        PURR_CHECK(purr_world_hash(&kept) == before);
        uint32_t count = 0;
        const purr_entity *const all = purr_entities_ordered(&world.entities, &count);
        int wrong = 0, rows = 0;
        for (uint32_t i = 0; i < count; i++) {
            if (!purr_has_Wide(&world, all[i])) continue;
            const Wide w = purr_get_Wide(&world, all[i]);
            const Plain p = purr_get_Plain(&world, all[i]);
            _Static_assert(sizeof w == sizeof p, "Plain is Wide's twin");
            wrong += memcmp(&w, &p, sizeof w) != 0;
            rows++;
        }
        PURR_CHECK(wrong == 0);
        PURR_CHECK(rows == 100);
    }
    purr_world_free(&kept);
    purr_world_free(&world);
}
