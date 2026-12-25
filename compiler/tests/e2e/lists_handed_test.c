// Lists handed to methods that change what they hold, and parameters typed as a list's interfaces.
// (compiler/csharp/tests/lists-handed, whose lowered Purr this is). lists_handed_csharp.h is the fixture's own
// lists-handed.csharp.expected, which purr-cs writes by running the same C# as plain C# (compiler/csharp/Cli/PlainRun.cs).

#include "game.h"
#include "lists_handed_csharp.h"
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
FIND(Barracks)

#define SAME(field) PURR_CHECK((long long)f.field == (long long)c->field)

PURR_TEST(lists_handed_is_as_in_csharp)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Barracks barracks = {0};
    // The scene's entities are made in the first tick: the ticks until each has run once count for nothing
    for (int i = 0; i < 4 && !(find_Barracks(&barracks) && barracks.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(find_Barracks(&barracks) && barracks.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Barracks / sizeof CSHARP_Barracks[0]);
    PURR_CHECK(ticks == 80);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        {
            Barracks f = {0};
            const csharp_Barracks *c = &CSHARP_Barracks[k - 1];
            PURR_REQUIRE(find_Barracks(&f));
            SAME(ticks); SAME(read); SAME(sum);
        }
    }
    purr_world_free(&world);
}
