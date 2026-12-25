// Everyday C# that stands for longer C# (a method named where a list or LINQ takes a function, `goto case`, a local
// function that uses its class) is in the simulation what it is in C# (compiler/csharp/tests/dotnet-longer, whose
// lowered Purr this is). dotnet_longer_csharp.h is the fixture's own dotnet-longer.csharp.expected, which purr-cs
// writes by running the same C# as plain C# (compiler/csharp/Cli/PlainRun.cs).

#include "game.h"
#include "dotnet_longer_csharp.h"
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
FIND(Named)
FIND(Phases)
FIND(Within)
FIND(Waited)

#define SAME(field) PURR_CHECK((long long)f.field == (long long)c->field)

PURR_TEST(csharp_read_as_longer_csharp_gives_what_csharp_gives_tick_by_tick)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Named named = {0};
    // The scene's entities are made in the first tick: the ticks until each has run once count for nothing
    for (int i = 0; i < 4 && !(find_Named(&named) && named.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(find_Named(&named) && named.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Named / sizeof CSHARP_Named[0]);
    PURR_CHECK(ticks == 40 && sizeof CSHARP_Phases / sizeof CSHARP_Phases[0] == 40 && sizeof CSHARP_Within / sizeof CSHARP_Within[0] == 40);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        {
            Named f = {0};
            const csharp_Named *c = &CSHARP_Named[k - 1];
            PURR_REQUIRE(find_Named(&f));
            SAME(ticks); SAME(digits); SAME(letters); SAME(heavy); SAME(weights); SAME(odd); SAME(best);
            SAME(firstOdd); SAME(removed); SAME(near); SAME(ordered); SAME(all); SAME(local); SAME(spaced);
            SAME(reach);
        }
        {
            Phases f = {0};
            const csharp_Phases *c = &CSHARP_Phases[k - 1];
            PURR_REQUIRE(find_Phases(&f));
            SAME(ticks); SAME(chased); SAME(cast); SAME(idle); SAME(dead); SAME(texts); SAME(sized); SAME(mixed);
            SAME(returned); SAME(phase);
        }
        {
            Within f = {0};
            const csharp_Within *c = &CSHARP_Within[k - 1];
            PURR_REQUIRE(find_Within(&f));
            SAME(ticks); SAME(power); SAME(twice); SAME(spent); SAME(called); SAME(walked); SAME(summed);
            SAME(filled); SAME(kept); SAME(worth); SAME(block); SAME(optional); SAME(ready);
        }
        // A coroutine that is a local function is the class's own
        Waited w = {0};
        PURR_REQUIRE(find_Waited(&w));
        PURR_CHECK(w.beats == w.beats2 && w.clock == w.clock2);
    }
    Waited w = {0};
    PURR_REQUIRE(find_Waited(&w));
    PURR_CHECK(w.beats == 5 && w.clock > 2.6f && w.clock < 2.7f);
    purr_world_free(&world);
}
