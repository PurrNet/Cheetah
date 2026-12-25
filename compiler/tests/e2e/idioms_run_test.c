// The code gameplay scripts are mostly made of, as it is written in Unity, is in the simulation what it is in C#
// (compiler/csharp/tests/idioms-run, whose lowered Purr this is). No number here is worked out by hand:
// idioms_run_csharp.h is the fixture's own idioms-run.csharp.expected, which purr-cs writes by running the same C# as
// plain C# (compiler/csharp/Cli/PlainRun.cs).

#include "game.h"
#include "idioms_run_csharp.h"
#include "purr_test.h"

static purr_world world;

static bool idioms(Idioms *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Idioms(&world, e)) continue;
        *out = purr_get_Idioms(&world, e);
        return true;
    }
    return false;
}

#define SAME(field) PURR_CHECK((long long)f.field == (long long)c->field)

static void same(const csharp_Idioms *c)
{
    Idioms f = {0};
    PURR_REQUIRE(idioms(&f));
    SAME(ticks); SAME(slotSum); SAME(added); SAME(ratio); SAME(deaths); SAME(filled); SAME(farthest);
    SAME(buffs); SAME(buffCount); SAME(sorted); SAME(found); SAME(gcd); SAME(primes); SAME(digits);
    SAME(grouped); SAME(biggest); SAME(weighted); SAME(summed); SAME(scaled); SAME(fib); SAME(split);
    SAME(swapped); SAME(best); SAME(textLength); SAME(words); SAME(picked); SAME(bits); SAME(graded);
    SAME(moved); SAME(angle); SAME(clamped); SAME(nested); SAME(jumped); SAME(stateNow); SAME(linq);
}

PURR_TEST(idioms_are_what_csharp_gives_tick_by_tick)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Idioms f = {0};
    // The scene's entities are made in the first tick: the ticks until the Idioms has run once count for nothing
    for (int i = 0; i < 4 && !(idioms(&f) && f.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(idioms(&f) && f.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Idioms / sizeof CSHARP_Idioms[0]);
    PURR_CHECK(ticks == 40);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        same(&CSHARP_Idioms[k - 1]);
    }
    purr_world_free(&world);
}
