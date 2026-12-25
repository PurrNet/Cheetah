// An object handed to methods of the class that hand it on, against C#
// (compiler/csharp/tests/data-passed, whose lowered Purr this is). data_passed_csharp.h is the fixture's own
// data-passed.csharp.expected, which purr-cs writes by running the same C# as plain C# (compiler/csharp/Cli/PlainRun.cs).

#include "game.h"
#include "data_passed_csharp.h"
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
FIND(Squads)

#define SAME(field) PURR_CHECK((long long)f.field == (long long)c->field)

PURR_TEST(data_passed_is_as_in_csharp)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Squads squads = {0};
    // The scene's entities are made in the first tick: the ticks until each has run once count for nothing
    for (int i = 0; i < 4 && !(find_Squads(&squads) && squads.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(find_Squads(&squads) && squads.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Squads / sizeof CSHARP_Squads[0]);
    PURR_CHECK(ticks == 80);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        {
            Squads f = {0};
            const csharp_Squads *c = &CSHARP_Squads[k - 1];
            PURR_REQUIRE(find_Squads(&f));
            SAME(ticks); SAME(dealt); SAME(turn); SAME(healed); SAME(seen); SAME(sum);
        }
    }
    purr_world_free(&world);
}
