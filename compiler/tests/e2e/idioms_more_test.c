// More of the code gameplay scripts are mostly made of (idioms_run_test.c), and .NET's own for tables and whole arrays,
// is in the simulation what it is in C# (compiler/csharp/tests/idioms-more, whose lowered Purr this is). No number here
// is worked out by hand: idioms_more_csharp.h is the fixture's own idioms-more.csharp.expected, which purr-cs writes by
// running the same C# as plain C# (compiler/csharp/Cli/PlainRun.cs).

#include "game.h"
#include "idioms_more_csharp.h"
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
FIND(More)
FIND(Tables)
FIND(Made)
FIND(Purse)

#define SAME(field) PURR_CHECK((long long)f.field == (long long)c->field)

static void same_more(const csharp_More *c)
{
    More f = {0};
    PURR_REQUIRE(find_More(&f));
    SAME(ticks); SAME(spanAt); SAME(spanHas); SAME(cost); SAME(cheapest); SAME(nameSum); SAME(seen);
    SAME(undone); SAME(wrapped); SAME(picked); SAME(built); SAME(changes); SAME(hpNow); SAME(far);
    SAME(arrived); SAME(side); SAME(tilt); SAME(spread); SAME(letters); SAME(hash); SAME(big);
    SAME(smallNow);
}

static void same_tables(const csharp_Tables *c)
{
    Tables f = {0};
    PURR_REQUIRE(find_Tables(&f));
    SAME(ticks); SAME(winner); SAME(moves); SAME(cools); SAME(looked); SAME(copied); SAME(filled); SAME(stored); SAME(found); SAME(got);
}

static void same_made(const csharp_Made *c)
{
    Made f = {0};
    PURR_REQUIRE(find_Made(&f));
    SAME(ticks); SAME(mood); SAME(found); SAME(typed); SAME(summed); SAME(big); SAME(small); SAME(read); SAME(rounds); SAME(zeros);
    PURR_CHECK(f.half == (float)c->half && f.wide == c->wide && f.moved == (float)c->moved);
}

static void same_purse(const csharp_Purse *c)
{
    Purse f = {0};
    PURR_REQUIRE(find_Purse(&f));
    SAME(ticks); SAME(total); SAME(most); SAME(many); SAME(worth); SAME(spent); SAME(rich); SAME(allSmall);
}

PURR_TEST(more_idioms_are_what_csharp_gives_tick_by_tick)
{
    purr_world_init(&world, 1.0f / 30.0f);
    More f = {0};
    // The scene's entities are made in the first tick: the ticks until each has run once count for nothing
    for (int i = 0; i < 4 && !(find_More(&f) && f.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(find_More(&f) && f.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_More / sizeof CSHARP_More[0]);
    PURR_CHECK(ticks == 40 && sizeof CSHARP_Tables / sizeof CSHARP_Tables[0] == 40);
    PURR_CHECK(sizeof CSHARP_Made / sizeof CSHARP_Made[0] == 40 && sizeof CSHARP_Purse / sizeof CSHARP_Purse[0] == 40);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        same_made(&CSHARP_Made[k - 1]);
        same_more(&CSHARP_More[k - 1]);
        same_tables(&CSHARP_Tables[k - 1]);
        same_purse(&CSHARP_Purse[k - 1]);
    }
    purr_world_free(&world);
}
