// A dictionary's value of the game's own class, changed through a loop's name or what TryGetValue gives, is the one the
// dictionary holds, as in C# (compiler/csharp/tests/data-mapped, whose lowered Purr this is). data_mapped_csharp.h is
// the fixture's own data-mapped.csharp.expected, which purr-cs writes by running the same C# as plain C#
// (compiler/csharp/Cli/PlainRun.cs).

#include "game.h"
#include "data_mapped_csharp.h"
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
FIND(Ledger)
FIND(Accounts)
FIND(Rooms)

#define SAME(field) PURR_CHECK((long long)f.field == (long long)c->field)

PURR_TEST(a_dictionarys_value_is_changed_where_it_is_as_in_csharp)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Ledger ledger = {0};
    // The scene's entities are made in the first tick: the ticks until each has run once count for nothing
    for (int i = 0; i < 4 && !(find_Ledger(&ledger) && ledger.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(find_Ledger(&ledger) && ledger.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Ledger / sizeof CSHARP_Ledger[0]);
    PURR_CHECK(ticks == 60 && sizeof CSHARP_Accounts / sizeof CSHARP_Accounts[0] == 60 && sizeof CSHARP_Rooms / sizeof CSHARP_Rooms[0] == 60);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        {
            Ledger f = {0};
            const csharp_Ledger *c = &CSHARP_Ledger[k - 1];
            PURR_REQUIRE(find_Ledger(&f));
            SAME(ticks); SAME(keyed); SAME(paired); SAME(valued); SAME(split); SAME(tried); SAME(picked); SAME(labels); SAME(all);
        }
        {
            Accounts f = {0};
            const csharp_Accounts *c = &CSHARP_Accounts[k - 1];
            PURR_REQUIRE(find_Accounts(&f));
            SAME(ticks); SAME(state); SAME(met); SAME(late); SAME(removed); SAME(sum);
        }
        {
            Rooms f = {0};
            const csharp_Rooms *c = &CSHARP_Rooms[k - 1];
            PURR_REQUIRE(find_Rooms(&f));
            SAME(ticks); SAME(objects); SAME(numbers); SAME(cut); SAME(sets);
        }
    }
    purr_world_free(&world);
}
