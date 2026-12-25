// An object handed to a method that keeps it is in one place at a time, as in C#
// (compiler/csharp/tests/data-handed, whose lowered Purr this is). data_handed_csharp.h is the fixture's own
// data-handed.csharp.expected, which purr-cs writes by running the same C# as plain C# (compiler/csharp/Cli/PlainRun.cs).

#include "game.h"
#include "data_handed_csharp.h"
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
FIND(Bags)
FIND(Crafts)

#define SAME(field) PURR_CHECK((long long)f.field == (long long)c->field)

PURR_TEST(data_handed_is_as_in_csharp)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Bags bags = {0};
    // The scene's entities are made in the first tick: the ticks until each has run once count for nothing
    for (int i = 0; i < 4 && !(find_Bags(&bags) && bags.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(find_Bags(&bags) && bags.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Bags / sizeof CSHARP_Bags[0]);
    PURR_CHECK(ticks == 80);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        {
            Bags f = {0};
            const csharp_Bags *c = &CSHARP_Bags[k - 1];
            PURR_REQUIRE(find_Bags(&f));
            SAME(ticks); SAME(state); SAME(last); SAME(tried); SAME(sum); SAME(rest);
        }
        {
            Crafts f = {0};
            const csharp_Crafts *c = &CSHARP_Crafts[k - 1];
            PURR_REQUIRE(find_Crafts(&f));
            SAME(ticks); SAME(built); SAME(sum);
        }
    }
    purr_world_free(&world);
}
