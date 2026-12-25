// A list picked from a stored list (`foes.OrderBy(...).Take(2).ToList()`, `hit.Add(foe)`) holds the stored list's own
// elements in C#: what is changed through it is changed there. In the simulation it is the list of their places
// (compiler/csharp/tests/data-picked, whose lowered Purr this is). data_picked_csharp.h is the fixture's own
// data-picked.csharp.expected, which purr-cs writes by running the same C# as plain C# (compiler/csharp/Cli/PlainRun.cs).

#include "game.h"
#include "data_picked_csharp.h"
#include "purr_test.h"

static purr_world world;

#define FIND(Type)                                                             \
    static bool find_##Type(Type *out)                                         \
    {                                                                          \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {            \
            const purr_entity e = purr_entity_in_slot(&world.entities, i);     \
            if (!purr_has_##Type(&world, e)) continue;                         \
            *out = purr_get_##Type(&world, e);                                 \
            return true;                                                       \
        }                                                                      \
        return false;                                                          \
    }
FIND(Ranks)
FIND(Gathers)
FIND(Kept)

#define SAME(field) PURR_CHECK((long long)f.field == (long long)c->field)

PURR_TEST(a_change_through_a_picked_list_is_the_stored_lists_as_in_csharp)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Ranks ranks = {0};
    // The scene's entities are made in the first tick: the ticks until each has run once count for nothing
    for (int i = 0; i < 4 && !(find_Ranks(&ranks) && ranks.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(find_Ranks(&ranks) && ranks.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Ranks / sizeof CSHARP_Ranks[0]);
    PURR_CHECK(ticks == 60 && sizeof CSHARP_Gathers / sizeof CSHARP_Gathers[0] == 60 && sizeof CSHARP_Kept / sizeof CSHARP_Kept[0] == 30);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        {
            Ranks f = {0};
            const csharp_Ranks *c = &CSHARP_Ranks[k - 1];
            PURR_REQUIRE(find_Ranks(&f));
            SAME(ticks); SAME(state); SAME(top); SAME(byIndex); SAME(looped); SAME(reversed); SAME(sorted); SAME(whole);
            SAME(chained); SAME(each); SAME(stale); SAME(all);
        }
        {
            Gathers f = {0};
            const csharp_Gathers *c = &CSHARP_Gathers[k - 1];
            PURR_REQUIRE(find_Gathers(&f));
            SAME(ticks); SAME(near); SAME(far); SAME(both); SAME(again); SAME(sum);
        }
        if (k > 30) continue;
        {
            Kept f = {0};
            const csharp_Kept *c = &CSHARP_Kept[k - 1];
            PURR_REQUIRE(find_Kept(&f));
            SAME(ticks); SAME(read); SAME(made);
        }
    }
    purr_world_free(&world);
}
