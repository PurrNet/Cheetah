// C#'s own statements and forms written in a simulated class are in the simulation what they are in C#
// (compiler/csharp/tests/forms-run, whose lowered Purr this is): `do ... while` with and without a `continue`,
// several locals in one declaration, a `for` with two variables and two steps, `switch` on text and with patterns
// and `when`, `switch` expressions on a number, a struct and a tuple, `is` with a property pattern, tuples returned,
// kept, compared and taken apart, two fields swapped, `foreach` that takes its element apart, local functions,
// `ref` locals, the lowest int, C#'s text escapes and `a = b = v;`. No number here is worked out by hand: forms_run_csharp.h is
// the fixture's own forms-run.csharp.expected, which purr-cs writes by compiling the same C# files as plain C#, calling each
// [Simulate] method in the order it is declared and writing every field down after each tick, and which its tests
// hold to the C# (compiler/csharp/Cli/PlainRun.cs).

#include "game.h"
#include "forms_run_csharp.h"
#include "purr_test.h"

static purr_world world;

static bool forms(Forms *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Forms(&world, e)) continue;
        *out = purr_get_Forms(&world, e);
        return true;
    }
    return false;
}

#define SAME(field) PURR_CHECK((long long)f.field == (long long)c->field)

PURR_TEST(forms_are_what_csharp_gives_tick_by_tick)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Forms f = {0};
    // The scene's entities are made in the first tick: the ticks until the Forms has run once count for nothing
    for (int i = 0; i < 4 && !(forms(&f) && f.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(forms(&f) && f.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Forms / sizeof CSHARP_Forms[0]);
    PURR_CHECK(ticks == 16);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        PURR_CHECK(forms(&f));
        const csharp_Forms *c = &CSHARP_Forms[k - 1];
        PURR_CHECK(c->ticks == k);
        SAME(ticks);
        // `do ... while`, several locals, the `for` of two variables
        SAME(loops);
        SAME(skipped);
        SAME(spread);
        // `switch` statements and expressions, `is`
        SAME(picked);
        SAME(sized);
        SAME(shapeScore);
        // Tuples, deconstruction, the swap
        SAME(least);
        SAME(most);
        SAME(first);
        SAME(second);
        SAME(nested);
        // `foreach (var (id, weight) in pairs)`
        SAME(listed);
        // Local functions
        SAME(counted);
        SAME(factorial);
        // `ref` locals
        SAME(stepped);
        SAME(laneSum);
        // The lowest int, and text with a tab, a carriage return, `\'`, `é` and a verbatim path
        SAME(lowest);
        SAME(texts);
        // `a = b = v;`
        SAME(chained);
        SAME(chainedToo);
        SAME(halved);
        // A `for` whose body changes its number
        SAME(kept);
        SAME(hopped);
    }
    purr_world_free(&world);
}
