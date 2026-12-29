// C# 12's collection expressions (`[]`, `[1, 2]`, `[..a, b]`) written in a simulated class are in the simulation what
// they are in C# (compiler/csharp/tests/listed-run, whose lowered Purr this is): in a field, a local, what a method is
// given and gives back, either side of `?:`, a `switch`'s arms, a cast, one in another, and with spreads. No number
// here is worked out by hand: listed_run_csharp.h is the fixture's own listed-run.csharp.expected, which purr-cs
// writes by compiling the same C# files as plain C#, calling each [Simulate] method in the order it is declared and
// writing every field down after each tick (compiler/csharp/Cli/PlainRun.cs).

#include "game.h"
#include "listed_run_csharp.h"
#include "purr_test.h"

static purr_world world;

static bool shelf(Shelf *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Shelf(&world, e)) continue;
        *out = purr_get_Shelf(&world, e);
        return true;
    }
    return false;
}

// The same as C# gives
#define SAME(field) PURR_CHECK((long long)s.field == (long long)c->field)

PURR_TEST(listed_is_what_csharp_gives_tick_by_tick)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Shelf s = {0};
    // The scene's entities are made in the first tick: the ticks until the Shelf has run once count for nothing
    for (int i = 0; i < 4 && !(shelf(&s) && s.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(shelf(&s) && s.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Shelf / sizeof CSHARP_Shelf[0]);
    PURR_CHECK(ticks == 24);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        PURR_CHECK(shelf(&s));
        const csharp_Shelf *c = &CSHARP_Shelf[k - 1];
        PURR_CHECK(c->ticks == k);
        SAME(ticks);
        SAME(began);
        SAME(stepped);
        SAME(kept);
        SAME(emptied);
        SAME(given);
        SAME(gaveBack);
        SAME(chosen);
        SAME(cast);
        SAME(nested);
        SAME(switched);
        SAME(seenCount);
        SAME(priced);
        SAME(queued);
        SAME(weighed);
        SAME(copied);
        SAME(joined);
        SAME(between);
        SAME(unique);
        SAME(widened);
        SAME(spreadKeys);
        SAME(spreadNested);
        SAME(read);
    }
    purr_world_free(&world);
}
