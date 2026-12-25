// A [Flags] enum written in C# is in the simulation what it is in C# (compiler/csharp/tests/identity-flags, whose
// lowered Purr this is): joined, tested, cleared, set in place, cast both ways, switched on, as text, handed to a
// method. No number here is worked out by hand: identity_flags_csharp.h is the fixture's own
// identity-flags.csharp.expected, which purr-cs writes by compiling the same C# files as plain C#, calling each
// [Simulate] method in the order it is declared and writing every field down after each tick, and which its tests
// hold to the C# (compiler/csharp/Cli/PlainRun.cs). Sixteen ticks take `open` through every value four members make.
//
// Where the simulation's flags are not C#'s (a value holds its members' bits and no other) is the second test:
// each number beside the one C# gives.

#include "game.h"
#include "identity_flags_csharp.h"
#include "purr_test.h"

static purr_world world;

static bool walls(Walls *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Walls(&world, e)) continue;
        *out = purr_get_Walls(&world, e);
        return true;
    }
    return false;
}

static bool strays(Strays *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Strays(&world, e)) continue;
        *out = purr_get_Strays(&world, e);
        return true;
    }
    return false;
}

#define SAME(field) PURR_CHECK((long long)w.field == (long long)c->field)

PURR_TEST(identity_flags_are_what_csharp_gives_tick_by_tick)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Walls w = {0};
    // The scene's entities are made in the first tick: the ticks until the Walls has run once count for nothing
    for (int i = 0; i < 4 && !(walls(&w) && w.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(walls(&w) && w.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Walls / sizeof CSHARP_Walls[0]);
    PURR_CHECK(ticks == 16);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        PURR_CHECK(walls(&w));
        const csharp_Walls *c = &CSHARP_Walls[k - 1];
        PURR_CHECK(c->ticks == k);
        // Turns: a value from a number, and one side of a `?:` that is C#'s 0
        SAME(ticks);
        SAME(open);
        SAME(traits);
        // Tests: HasFlag, the masks against zero, the whole value against zero and against members
        SAME(tests);
        SAME(any);
        // Joins: `|`, `&`, `^`, `~`, their compound forms, a list's element
        SAME(joined);
        SAME(both);
        SAME(either);
        SAME(rest);
        SAME(cleared);
        SAME(sets);
        SAME(pick);
        SAME(last);
        SAME(mood);
        SAME(teams);
        SAME(seenCount);
        // Numbers: the casts, both ways
        SAME(number);
        SAME(back);
        SAME(low);
        SAME(none);
        SAME(wide);
        SAME(narrowed);
        SAME(mode);
        SAME(fromSides);
        SAME(fromSome);
        PURR_CHECK(w.half == c->half);
        // Says: the switch, the text, the methods
        SAME(kind);
        SAME(texts);
        SAME(handed);
        SAME(top);
        // Zeros: C#'s 0 beside `>`, as a label and from a method, and a parameter's own value
        SAME(over);
        SAME(given);
        SAME(zero);
    }
    purr_world_free(&world);
}

PURR_TEST(identity_flags_hold_their_members_bits_and_no_other)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Strays s = {0};
    for (int i = 0; i < 4 && !(strays(&s) && s.text != 0); i++) purr_world_tick(&world);
    PURR_CHECK(strays(&s) && s.held == Sides_Left && s.seventeen == 17);
    PURR_CHECK(CSHARP_Strays[0].held == 1 && CSHARP_Strays[0].seventeen == 17);
    // `(Traits)(-1)`, every bit together: every member (1 | 2 | 4 | 1 << 30), where C#'s is the number itself
    PURR_CHECK(s.every == 1073741831 && CSHARP_Strays[0].every == -1);
    // `~Left`: the other members, where C#'s is every other bit of the byte
    PURR_CHECK(s.others == 14 && CSHARP_Strays[0].others == 254);
    // `(Sides)17`: Left, the 16 no member has dropped, where C# keeps it
    PURR_CHECK(s.kept == 1 && CSHARP_Strays[0].kept == 17);
    // An enum with no [Flags] that is joined: "Red, Blue", where C#'s text is "3" until the enum is marked
    PURR_CHECK(s.text == 9 && CSHARP_Strays[0].text == 1);
    purr_world_free(&world);
}
