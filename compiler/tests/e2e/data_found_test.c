// A local that names one of a list's elements, or none (`null`, a search with nothing found), is its place in the list in
// the simulation, and gives what C#'s object gives (compiler/csharp/tests/data-found, whose lowered Purr this is).
// data_found_csharp.h is the fixture's own data-found.csharp.expected, which purr-cs writes by running the same C# as
// plain C# (compiler/csharp/Cli/PlainRun.cs).

#include "game.h"
#include "data_found_csharp.h"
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
FIND(Hoard)
FIND(Guards)
FIND(Rota)

#define SAME(field) PURR_CHECK((long long)f.field == (long long)c->field)
#define EXACT(field) PURR_CHECK(f.field == c->field)

PURR_TEST(an_element_found_in_a_list_is_what_csharp_gives_tick_by_tick)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Hoard hoard = {0};
    // The scene's entities are made in the first tick: the ticks until each has run once count for nothing
    for (int i = 0; i < 4 && !(find_Hoard(&hoard) && hoard.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(find_Hoard(&hoard) && hoard.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Hoard / sizeof CSHARP_Hoard[0]);
    PURR_CHECK(ticks == 80 && sizeof CSHARP_Guards / sizeof CSHARP_Guards[0] == 40 && sizeof CSHARP_Rota / sizeof CSHARP_Rota[0] == 40);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        {
            Hoard f = {0};
            const csharp_Hoard *c = &CSHARP_Hoard[k - 1];
            PURR_REQUIRE(find_Hoard(&f));
            SAME(ticks); SAME(best); SAME(bestAt); SAME(last); SAME(none); SAME(found); SAME(foundLast); SAME(sorted);
            SAME(sortedDown); SAME(least); SAME(most); SAME(removed); SAME(swapped); SAME(picked); SAME(fixedBest);
            SAME(marks); SAME(total); SAME(others); SAME(next); SAME(state); EXACT(worth);
        }
        if (k > 40) continue;
        {
            Guards f = {0};
            const csharp_Guards *c = &CSHARP_Guards[k - 1];
            PURR_REQUIRE(find_Guards(&f));
            SAME(ticks); SAME(nearest); SAME(named); SAME(none); SAME(turns);
        }
        {
            Rota f = {0};
            const csharp_Rota *c = &CSHARP_Rota[k - 1];
            PURR_REQUIRE(find_Rota(&f));
            SAME(ticks); SAME(taken); SAME(left);
        }
    }
    purr_world_free(&world);
}
