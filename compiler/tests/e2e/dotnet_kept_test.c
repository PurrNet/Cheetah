// Everyday C# over what a class keeps (loops that change what a `Where` leaves, a dictionary's entries with their type
// written, get-or-add on one line, `Enum`'s functions of names, a wait kept in a field) is in the simulation what it is
// in C# (compiler/csharp/tests/dotnet-kept, whose lowered Purr this is). dotnet_kept_csharp.h is the fixture's own
// dotnet-kept.csharp.expected, which purr-cs writes by running the same C# as plain C# (compiler/csharp/Cli/PlainRun.cs).

#include "game.h"
#include "dotnet_kept_csharp.h"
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
FIND(Bag)
FIND(Kinds)
FIND(Beats)

#define SAME(field) PURR_CHECK((long long)f.field == (long long)c->field)

PURR_TEST(everyday_csharp_gives_what_csharp_gives_tick_by_tick)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Bag bag = {0};
    // The scene's entities are made in the first tick: the ticks until each has run once count for nothing
    for (int i = 0; i < 4 && !(find_Bag(&bag) && bag.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(find_Bag(&bag) && bag.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Bag / sizeof CSHARP_Bag[0]);
    PURR_CHECK(ticks == 60 && sizeof CSHARP_Kinds / sizeof CSHARP_Kinds[0] == 60);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        {
            Bag f = {0};
            const csharp_Bag *c = &CSHARP_Bag[k - 1];
            PURR_REQUIRE(find_Bag(&f));
            SAME(ticks); SAME(left); SAME(asked); SAME(total); SAME(hash); SAME(entries); SAME(sizes); SAME(noted);
            SAME(arrayed); SAME(stopped); SAME(nested); SAME(reversed);
        }
        {
            Kinds f = {0};
            const csharp_Kinds *c = &CSHARP_Kinds[k - 1];
            PURR_REQUIRE(find_Kinds(&f));
            SAME(ticks); SAME(parsed); SAME(wares); SAME(slots); SAME(moods); SAME(loose); SAME(failed);
            SAME(defined); SAME(definedInt); SAME(definedText); SAME(definedFlags); SAME(names); SAME(values);
            SAME(kept); SAME(counted); SAME(every); SAME(nameHash); SAME(noNameHash); SAME(allHash); SAME(slotNameHash);
            SAME(whole); SAME(fraction); SAME(numbers);
        }
        // A wait kept is the wait made where it is yielded
        Beats b = {0};
        PURR_REQUIRE(find_Beats(&b));
        PURR_CHECK(b.beats == b.beats2 && b.longs == b.longs2 && b.steps == b.steps2 && b.locals == b.locals2 && b.changed == b.changed2);
    }
    Beats b = {0};
    PURR_REQUIRE(find_Beats(&b));
    // (0.1 s is three ticks, 0.2 s six, 0.15 s five; then a second)
    PURR_CHECK(b.beats >= 19 && b.beats <= 20 && b.longs >= 10 && b.steps == 25 && b.locals == 4 && b.changed >= 1);
    purr_world_free(&world);
}
