#include <string.h>

#include "game.h"
#include "purr_test.h"

// Every Wide against its twin, whose loops go a row at a time, and the loops that look at the row before against what
// they have to come to. `snapshot`: a copy of the world is kept from each tick, as a client keeps one, so that the
// loops write into pages of their own; without one they write where the rows are.
static void ticks(const bool snapshot)
{
    static purr_world world, kept;
    memset(&world, 0, sizeof world);
    memset(&kept, 0, sizeof kept);
    purr_world_init(&world, 1.0f / 60.0f);
    int were = 0, least = 1 << 30;
    for (int tick = 0; tick < 8; tick++) {
        uint64_t before = 0;
        if (snapshot) {
            purr_world_free(&kept);
            purr_world_copy(&kept, &world);
            before = purr_world_hash(&kept);
        }
        purr_world_tick(&world);
        if (snapshot) PURR_CHECK(purr_world_hash(&kept) == before);
        uint32_t count = 0;
        const purr_entity *const all = purr_entities_ordered(&world.entities, &count);
        int rows = 0, wrong = 0, few_sum = 0;
        for (uint32_t i = 0; i < count; i++) {
            if (!purr_has_Wide(&world, all[i])) continue;
            const Wide wide = purr_get_Wide(&world, all[i]);
            const Plain plain = purr_get_Plain(&world, all[i]);
            _Static_assert(sizeof wide == sizeof plain, "Plain is Wide's twin");
            wrong += memcmp(&wide, &plain, offsetof(Wide, log)) != 0;
            // Turn and Look each add one to seen, so a row has been through half as many ticks
            const Few few = purr_get_Few(&world, all[i]);
            wrong += few.a != wide.id || wide.kept != wide.id * 3 || few.b != wide.seen / 2 * (few.a % 2 == 0 ? few.a : -1);
            few_sum += few.a;
            rows++;
        }
        PURR_CHECK(wrong == 0);
        if (tick != 2 && tick != 3 && tick != 4) PURR_CHECK(world.Sums.few == few_sum); // Rows went or came after Turn
        PURR_CHECK(world.Sums.wide == world.Sums.plain && world.Sums.rows > 0);
        // Chain numbers the rows from one, and ChainThrough adds them up
        PURR_CHECK(world.Sums.chained == (int32_t)((int64_t)world.Sums.rows * (world.Sums.rows + 1) / 2));
        if (rows < least) least = rows;
        were = rows > were ? rows : were;
    }
    PURR_CHECK(were >= 3000 && least < 2400); // Rows went, and some came where they had been
    purr_world_free(&kept);
    purr_world_free(&world);
}

PURR_TEST(rows_put_back_in_blocks_are_the_rows_put_back_one_by_one)
{
    ticks(false);
}

PURR_TEST(rows_put_back_in_blocks_leave_a_snapshot_as_it_was)
{
    ticks(true);
}
