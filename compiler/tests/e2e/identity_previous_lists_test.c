// What a component's lists, maps and classes had as the tick started, in a game written in C# (compiler/csharp/tests/
// identity-previous-lists, whose lowered Purr this is). Every number is worked out by hand from the C#: in a runner's eighth
// tick, its target is read as its seventh left it.
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static void check(const int runner, const char *what, const int is, const int wanted)
{
    if (is != wanted) printf("    runner %d's %s is %d, not %d\n", runner, what, is, wanted);
    PURR_CHECK(is == wanted);
}

PURR_TEST(identity_previous_lists_are_as_the_tick_started)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Runner of[4] = {0};
    for (int i = 0; i < 20 && of[1].ticks < 8; i++) {
        purr_world_tick(&world);
        for (uint32_t k = 0; k < world.entities.next_unused; k++) {
            const purr_entity e = purr_entity_in_slot(&world.entities, k);
            if (!purr_entity_alive(&world.entities, e) || !purr_has_Runner(&world, e)) continue;
            const Runner found = purr_get_Runner(&world, e);
            PURR_REQUIRE(found.id >= 1 && found.id <= 3);
            of[found.id] = found;
        }
    }
    PURR_REQUIRE(of[1].ticks == 8 && of[2].ticks == 8 && of[3].ticks == 8);
    check(1, "count", of[1].count, 0); // (It has no target)
    for (int i = 2; i < 4; i++) {
        check(i, "count", of[i].count, 4);
        check(i, "first", of[i].first, 3);
        check(i, "last", of[i].last, 6);
        check(i, "looped", of[i].looped, 3456);
        check(i, "helped", of[i].helped, 18);
        check(i, "added", of[i].added, 36);
        check(i, "mapped", of[i].mapped, 66);
        check(i, "coins", of[i].coins, 14);
        check(i, "notes", of[i].notes, 7);
        check(i, "inBags", of[i].inBags, 12);
        check(i, "whole", of[i].whole, 7407);
        check(i, "mine", of[i].mine, 54);
    }
    purr_world_free(&world);
}
