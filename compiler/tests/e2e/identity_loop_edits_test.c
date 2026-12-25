// Changes through a reference in a loop (compiler/csharp/tests/identity-loop-edits, whose lowered Purr this is): an
// Edit is written where what names its entity has the value C# reads there, so each turn of a loop changes the unit
// that turn names. Every number below is worked out by hand from the C#.
//
// The Squad holds four units, a to d, of 10 hp, and a spare outside every range. Each tick its Drill runs another
// loop: tick 1 sets every unit's hp to 0 by the `for`'s own variable; tick 2 sets c and d to 2, under an `if` of the
// variable; tick 3 sets b and c to 3 through a local of the loop's block; tick 4 sets a to c to 4 by a field the
// incrementors move on, then b to d to 40 by a local declared before the `if`, which they move on too; tick 5 sets b
// and c to 5 by a counter the body moves on, then c and d to 6 by `units[n++]`; tick 6 adds 1 to a three times;
// tick 7 sets all four to 7 in a `while`; tick 8 sets d to 8 through a local of a `switch`'s section. An Edit
// worked out once around a loop would change one unit where C# changes each.

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static int find_squad(purr_entity *found)
{
    int squads = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_entity_alive(&world.entities, e) && purr_has_Squad(&world, e)) {
            *found = e;
            squads++;
        }
    }
    return squads;
}

// A unit's hp, or -1 where the entity has no Unit
static int hp(purr_entity e)
{
    return purr_has_Unit(&world, e) ? purr_get_Unit(&world, e).hp : -1;
}

PURR_TEST(identity_loop_edits_each_turn_changes_the_unit_it_names)
{
    purr_world_init(&world, 1.0f / 30.0f);
    // What each unit's hp is after the tick its Squad has drilled for: a, b, c, d
    static const int after[8][4] = {
        {0, 0, 0, 0},     // every unit, by the `for`'s own variable
        {0, 0, 2, 2},     // c and d, under `if (i > 1)`
        {0, 3, 3, 2},     // b and c, through `at`
        {4, 40, 40, 40},  // a to c by the field `n`, then b to d by the local `k`
        {4, 5, 6, 6},     // b and c by `n++` in the body, then c and d by `units[n++]`
        {7, 5, 6, 6},     // a, three times
        {7, 7, 7, 7},     // every unit, in the `while`
        {7, 7, 7, 8},     // d, through the section's local
    };
    purr_entity squad = {0};
    // The scene's objects are made in the first tick: the ticks until the Squad has drilled once count for nothing
    for (int i = 0; i < 4 && !(find_squad(&squad) == 1 && purr_get_Squad(&world, squad).ticks == 1); i++)
        purr_world_tick(&world);
    PURR_REQUIRE(find_squad(&squad) == 1);
    for (int t = 1; t <= 8; t++) {
        if (t > 1)
            purr_world_tick(&world);
        const Squad s = purr_get_Squad(&world, squad);
        PURR_REQUIRE(s.ticks == t);
        PURR_REQUIRE(purr_list_count(s.units) == 4);
        int got[4];
        for (int u = 0; u < 4; u++) {
            const purr_entity *unit = purr_list_at(s.units, u, sizeof(purr_entity));
            PURR_REQUIRE(unit != NULL);
            PURR_CHECK(purr_get_Unit(&world, *unit).mark == u + 1);
            got[u] = hp(*unit);
        }
        printf("    tick %d: %d %d %d %d, spare %d\n", t, got[0], got[1], got[2], got[3], hp(s.spare));
        for (int u = 0; u < 4; u++)
            PURR_CHECK(got[u] == after[t - 1][u]);
        // The spare is in no loop's range
        PURR_CHECK(hp(s.spare) == 10);
    }
    purr_world_free(&world);
}
