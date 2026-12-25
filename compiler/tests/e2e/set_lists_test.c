// A set compared with a list or a set, and a list read from a place on, are what C# gives
// (compiler/csharp/tests/set-lists, whose lowered Purr this is). set_lists_csharp.h is the fixture's own
// set-lists.csharp.expected, which purr-cs writes by running the same C# as plain C# (compiler/csharp/Cli/PlainRun.cs).

#include "game.h"
#include "set_lists_csharp.h"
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
FIND(Pools)

#define SAME(field) PURR_CHECK((long long)f.field == (long long)c->field)

PURR_TEST(set_lists_is_as_in_csharp)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Pools pools = {0};
    // The scene's entities are made in the first tick: the ticks until each has run once count for nothing
    for (int i = 0; i < 4 && !(find_Pools(&pools) && pools.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(find_Pools(&pools) && pools.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Pools / sizeof CSHARP_Pools[0]);
    PURR_CHECK(ticks == 80);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        {
            Pools f = {0};
            const csharp_Pools *c = &CSHARP_Pools[k - 1];
            PURR_REQUIRE(find_Pools(&f));
            SAME(ticks); SAME(state); SAME(withSet); SAME(withList); SAME(shared); SAME(places); SAME(past);
        }
    }
    purr_world_free(&world);
}
