// What the Board of compiler/csharp/tests/small-forms works out as it is spawned, whose lowered Purr this is. Each value is
// what C# itself answers for the same lines.

#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool reads(const purr_text text, const char *expected)
{
    const purr_str s = purr_text_read(&world.heap, text);
    return s.bytes == (int32_t)strlen(expected) && memcmp(s.ptr, expected, strlen(expected)) == 0;
}

PURR_TEST(small_forms_answer_as_csharp_does)
{
    purr_world_init(&world, 1.0f / 30.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    bool found = false;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Board(&world, e)) continue;
        found = true;
        const Board b = purr_get_Board(&world, e);
        PURR_CHECK(reads(b.said, "Say \"hi\" twice"));
        PURR_CHECK(reads(b.joined, "1, 2, 3"));
        PURR_CHECK(reads(b.smaller, "fig"));
        PURR_CHECK(b.lower == 3);
        PURR_CHECK(b.middle == 2233); // The range is an array of its own
        PURR_CHECK(b.counted == 2);
        PURR_CHECK(b.same == 1);
        PURR_CHECK(b.sums == 36); // 3 by the method that takes an array, 6 by the one that takes a list
        PURR_CHECK(b.cut == 6);
        PURR_CHECK(b.kept == 4);
        PURR_CHECK(b.full == 217);
        PURR_CHECK(b.emptied == 20);
        PURR_CHECK(b.mapped == 4);
        PURR_CHECK(b.deep == 12);
        PURR_CHECK(b.woken == 56);
    }
    PURR_CHECK(found);
    purr_world_free(&world);
}
