// An object asked for that may not be there (`?.`, `is {}`, `??`, a method that gives one or null), as in C#
// (compiler/csharp/tests/data-none, whose lowered Purr this is). data_none_csharp.h is the fixture's own
// data-none.csharp.expected, which purr-cs writes by running the same C# as plain C# (compiler/csharp/Cli/PlainRun.cs).

#include "game.h"
#include "data_none_csharp.h"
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
FIND(Asks)
FIND(Hands)
FIND(Slots)

#define SAME(field) PURR_CHECK((long long)f.field == (long long)c->field)

PURR_TEST(an_object_that_may_not_be_there_is_asked_for_as_in_csharp)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Asks asks = {0};
    // The scene's entities are made in the first tick: the ticks until each has run once count for nothing
    for (int i = 0; i < 4 && !(find_Asks(&asks) && asks.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(find_Asks(&asks) && asks.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Asks / sizeof CSHARP_Asks[0]);
    PURR_CHECK(ticks == 80 && sizeof CSHARP_Hands / sizeof CSHARP_Hands[0] == 80 && sizeof CSHARP_Slots / sizeof CSHARP_Slots[0] == 80);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        {
            Asks f = {0};
            const csharp_Asks *c = &CSHARP_Asks[k - 1];
            PURR_REQUIRE(find_Asks(&f));
            SAME(ticks); SAME(state); SAME(read); SAME(compared); SAME(matched); SAME(looped); SAME(kept); SAME(rows); SAME(sum);
        }
        {
            Hands f = {0};
            const csharp_Hands *c = &CSHARP_Hands[k - 1];
            PURR_REQUIRE(find_Hands(&f));
            SAME(ticks); SAME(state); SAME(found); SAME(changed); SAME(turns); SAME(sum);
        }
        {
            Slots f = {0};
            const csharp_Slots *c = &CSHARP_Slots[k - 1];
            PURR_REQUIRE(find_Slots(&f));
            SAME(ticks); SAME(state); SAME(found); SAME(placed); SAME(sum);
        }
    }
    purr_world_free(&world);
}
