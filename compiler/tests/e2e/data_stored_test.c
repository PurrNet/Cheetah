// An object handed from one list, queue, stack, dictionary or field to another is in one place at a time, as in C#
// (compiler/csharp/tests/data-stored, whose lowered Purr this is). data_stored_csharp.h is the fixture's own
// data-stored.csharp.expected, which purr-cs writes by running the same C# as plain C# (compiler/csharp/Cli/PlainRun.cs).

#include "game.h"
#include "data_stored_csharp.h"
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
FIND(Stacks)
FIND(Orders)
FIND(Boosts)

#define SAME(field) PURR_CHECK((long long)f.field == (long long)c->field)

PURR_TEST(an_object_stored_is_the_stored_one_as_in_csharp)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Stacks stacks = {0};
    // The scene's entities are made in the first tick: the ticks until each has run once count for nothing
    for (int i = 0; i < 4 && !(find_Stacks(&stacks) && stacks.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(find_Stacks(&stacks) && stacks.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Stacks / sizeof CSHARP_Stacks[0]);
    PURR_CHECK(ticks == 80 && sizeof CSHARP_Orders / sizeof CSHARP_Orders[0] == 80);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        {
            Stacks f = {0};
            const csharp_Stacks *c = &CSHARP_Stacks[k - 1];
            PURR_REQUIRE(find_Stacks(&f));
            SAME(ticks); SAME(state); SAME(made); SAME(bags); SAME(chests); SAME(belts);
        }
        {
            Orders f = {0};
            const csharp_Orders *c = &CSHARP_Orders[k - 1];
            PURR_REQUIRE(find_Orders(&f));
            SAME(ticks); SAME(state); SAME(read); SAME(queued); SAME(desks); SAME(sum); SAME(turn);
        }
        {
            Boosts f = {0};
            const csharp_Boosts *c = &CSHARP_Boosts[k - 1];
            PURR_REQUIRE(find_Boosts(&f));
            SAME(ticks); SAME(read); SAME(shown); SAME(kept); SAME(sum);
        }
    }
    purr_world_free(&world);
}
