// C#'s arrays of two and three dimensions, and ones longer than a literal, are in the simulation what they are in C#
// (compiler/csharp/tests/arrays-many, whose lowered Purr this is). No number here is worked out by hand:
// arrays_many_csharp.h is the fixture's own arrays-many.csharp.expected, which purr-cs writes by running the same C# as
// plain C# (compiler/csharp/Cli/PlainRun.cs).

#include "game.h"
#include "arrays_many_csharp.h"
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
FIND(Boards)
FIND(Sheets)

#define SAME(field) PURR_CHECK((long long)f.field == (long long)c->field)

static void same_boards(const csharp_Boards *c)
{
    Boards f = {0};
    PURR_REQUIRE(find_Boards(&f));
    SAME(ticks); SAME(rows); SAME(landed); SAME(wellHash); SAME(living); SAME(warm); SAME(handed);
}

static void same_sheets(const csharp_Sheets *c)
{
    Sheets f = {0};
    PURR_REQUIRE(find_Sheets(&f));
    SAME(ticks); SAME(cellSum); SAME(tileSum); SAME(nameSum); SAME(cubeSum); SAME(rowSum); SAME(roomSum);
    SAME(keptSum); SAME(bounds);
}

PURR_TEST(arrays_of_many_dimensions_are_what_csharp_gives_tick_by_tick)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Boards f = {0};
    // The scene's entities are made in the first tick: the ticks until each has run once count for nothing
    for (int i = 0; i < 4 && !(find_Boards(&f) && f.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(find_Boards(&f) && f.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Boards / sizeof CSHARP_Boards[0]);
    PURR_CHECK(ticks == 40 && sizeof CSHARP_Sheets / sizeof CSHARP_Sheets[0] == 40);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        same_boards(&CSHARP_Boards[k - 1]);
        same_sheets(&CSHARP_Sheets[k - 1]);
    }
    purr_world_free(&world);
}
