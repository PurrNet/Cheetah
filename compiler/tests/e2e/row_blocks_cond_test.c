#include <string.h>

#include "game.h"
#include "purr_test.h"

static void run_modes(const bool snapshot)
{
    static purr_world world, kept;
    memset(&world, 0, sizeof world);
    memset(&kept, 0, sizeof kept);
    purr_world_init(&world, 1.0f / 60.0f);
    // Test mode 0 (never observe), mode 1 (every row observes), mode 2 (sporadic observe), plus early break
    static const int modes[] = {0, 2, 1, 0, 2, 1};
    static const int stops[] = {0, 53, 16, 17, 1, 0};
    for (int tick = 0; tick < 6; tick++) {
        world.Config.mode = modes[tick];
        world.Config.stopAt = stops[tick];
        uint64_t before = 0;
        if (snapshot) {
            purr_world_free(&kept);
            purr_world_copy(&kept, &world);
            before = purr_world_hash(&kept);
        }
        purr_world_tick(&world);
        if (snapshot) PURR_CHECK(purr_world_hash(&kept) == before);
        PURR_CHECK(world.Sums.wideShow == world.Sums.plainShow);
        PURR_CHECK(world.Sums.wideBreak == world.Sums.plainBreak);
        if (modes[tick] != 0) PURR_CHECK(world.Sums.wideShow != 0);
        if (stops[tick] > 0) PURR_CHECK(world.Sums.wideBreak == stops[tick]);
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
        PURR_CHECK(wrong == 0 && rows > 800);
    }
    purr_world_free(&kept);
    purr_world_free(&world);
}

PURR_TEST(conditional_flush_matches_row_by_row)
{
    run_modes(false);
}

PURR_TEST(conditional_flush_leaves_snapshot_untouched)
{
    run_modes(true);
}
