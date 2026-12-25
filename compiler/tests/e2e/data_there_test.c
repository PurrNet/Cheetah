// A method that asks whether it was handed an object at all: fields, elements, searches, a dictionary's values and null.
// (compiler/csharp/tests/data-there, whose lowered Purr this is). data_there_csharp.h is the fixture's own
// data-there.csharp.expected, which purr-cs writes by running the same C# as plain C# (compiler/csharp/Cli/PlainRun.cs).

#include "game.h"
#include "data_there_csharp.h"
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
FIND(Ward)

#define SAME(field) PURR_CHECK((long long)f.field == (long long)c->field)

PURR_TEST(data_there_is_as_in_csharp)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Ward ward = {0};
    // The scene's entities are made in the first tick: the ticks until each has run once count for nothing
    for (int i = 0; i < 4 && !(find_Ward(&ward) && ward.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(find_Ward(&ward) && ward.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Ward / sizeof CSHARP_Ward[0]);
    PURR_CHECK(ticks == 80);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        {
            Ward f = {0};
            const csharp_Ward *c = &CSHARP_Ward[k - 1];
            PURR_REQUIRE(find_Ward(&f));
            SAME(ticks); SAME(missed); SAME(read); SAME(kept); SAME(sum);
        }
    }
    purr_world_free(&world);
}
