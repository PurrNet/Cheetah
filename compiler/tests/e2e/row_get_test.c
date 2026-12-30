#include <string.h>

#include "game.h"
#include "purr_test.h"

PURR_TEST(row_get_matches_world_get)
{
    static purr_world world, kept;
    memset(&world, 0, sizeof world);
    memset(&kept, 0, sizeof kept);
    purr_world_init(&world, 1.0f / 60.0f);
    for (int tick = 0; tick < 5; tick++) {
        purr_world_free(&kept);
        purr_world_copy(&kept, &world);
        const uint64_t before = purr_world_hash(&kept);
        purr_world_tick(&world);
        PURR_CHECK(purr_world_hash(&kept) == before);
        PURR_CHECK(world.Sums.wideAfterBlock == world.Sums.plainAfterBlock);
        PURR_CHECK(world.Sums.wideUncondAfter == world.Sums.plainUncondAfter);
        PURR_CHECK(world.Sums.widePartial == world.Sums.plainPartial);
        PURR_CHECK(world.Sums.wideBeforeAfter == world.Sums.plainBeforeAfter);
        PURR_CHECK(world.Sums.wideNarrow == world.Sums.plainNarrow);
        PURR_CHECK(world.Sums.wideMany == world.Sums.plainMany);
        PURR_CHECK(world.Sums.wideMutate == world.Sums.plainMutate);
        PURR_CHECK(world.Sums.wideOther == world.Sums.plainOther);
        PURR_CHECK(world.Sums.wideNested == world.Sums.plainNested);
        PURR_CHECK(world.Sums.wideCond == world.Sums.plainCond);
        PURR_CHECK(world.Sums.wideOuterEdit == world.Sums.plainOuterEdit);
        PURR_CHECK(world.Sums.wideListEdit == world.Sums.plainListEdit);
        PURR_CHECK(world.Sums.wideRounds == world.Sums.plainRounds);
        PURR_CHECK(world.Sums.wideAnd == world.Sums.plainAnd);
        PURR_CHECK(world.Sums.wideIndexed == world.Sums.plainIndexed);
        PURR_CHECK(world.Sums.wideAfterBlock != 0);
        PURR_CHECK(world.Sums.wideOuterEdit != 0);
        uint32_t count = 0;
        const purr_entity *const all = purr_entities_ordered(&world.entities, &count);
        int wrong = 0, rows = 0;
        for (uint32_t i = 0; i < count; i++) {
            const bool hw = purr_has_Wide(&world, all[i]);
            const bool hp = purr_has_Plain(&world, all[i]);
            PURR_CHECK(hw == hp);
            if (!hw) continue;
            const Wide w = purr_get_Wide(&world, all[i]);
            const Plain p = purr_get_Plain(&world, all[i]);
            _Static_assert(sizeof w == sizeof p, "Plain is Wide's twin");
            wrong += memcmp(&w, &p, sizeof w) != 0;
            rows++;
        }
        PURR_CHECK(wrong == 0 && rows >= 60);
    }
    purr_world_free(&kept);
    purr_world_free(&world);
}
