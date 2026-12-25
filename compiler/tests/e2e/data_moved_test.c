// An object handed from one list, queue, stack, dictionary or field to another is in one place at a time, as in C#
// (compiler/csharp/tests/data-moved, whose lowered Purr this is). data_moved_csharp.h is the fixture's own
// data-moved.csharp.expected, which purr-cs writes by running the same C# as plain C# (compiler/csharp/Cli/PlainRun.cs).

#include "game.h"
#include "data_moved_csharp.h"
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
FIND(Moves)
FIND(Culls)

#define SAME(field) PURR_CHECK((long long)f.field == (long long)c->field)

PURR_TEST(an_object_moved_is_in_one_place_as_in_csharp)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Moves moves = {0};
    // The scene's entities are made in the first tick: the ticks until each has run once count for nothing
    for (int i = 0; i < 4 && !(find_Moves(&moves) && moves.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(find_Moves(&moves) && moves.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Moves / sizeof CSHARP_Moves[0]);
    PURR_CHECK(ticks == 80 && sizeof CSHARP_Culls / sizeof CSHARP_Culls[0] == 80);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        {
            Moves f = {0};
            const csharp_Moves *c = &CSHARP_Moves[k - 1];
            PURR_REQUIRE(find_Moves(&f));
            SAME(ticks); SAME(state); SAME(shuffled); SAME(traded); SAME(drawn); SAME(best); SAME(queued); SAME(stacked);
            SAME(mapped); SAME(sorted); SAME(all);
        }
        {
            Culls f = {0};
            const csharp_Culls *c = &CSHARP_Culls[k - 1];
            PURR_REQUIRE(find_Culls(&f));
            SAME(ticks); SAME(state); SAME(one); SAME(copied); SAME(tested); SAME(listed); SAME(found); SAME(back); SAME(sum);
        }
    }
    purr_world_free(&world);
}
