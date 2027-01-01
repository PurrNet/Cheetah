// What the Board and the Pack of compiler/csharp/tests/small-forms work out as they are spawned, whose lowered Purr this is. Each value
// is what C# itself answers for the same lines.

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
    found = false;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Pack(&world, e)) continue;
        found = true;
        const Pack p = purr_get_Pack(&world, e);
        PURR_CHECK(p.ordered == 122331);
        PURR_CHECK(p.passed == 2);
        PURR_CHECK(p.copied == 3); // `.ToList()` is a copy, so the loop may add to the list it came from
        PURR_CHECK(p.grouped == 321222);
        PURR_CHECK(p.zipped == 29);
        PURR_CHECK(p.lined == 22);
        PURR_CHECK(p.piled == 322113); // A stack is read from its top
        PURR_CHECK(p.nested == 5527); // 500 + 12 + 3, and 5012 of the filtered loop
        PURR_CHECK(p.found == 3);
        PURR_CHECK(p.counted == 2);
        PURR_CHECK(p.needed == 10);
        PURR_CHECK(p.had == 6);
        PURR_CHECK(p.missing == 23);
        PURR_CHECK(p.twice == 2);
        PURR_CHECK(p.near == 111111);
        PURR_CHECK(p.far == 110);
        PURR_CHECK(p.halved == 25362); // 253 for the purse, 6 and 2 for the sack
        PURR_CHECK(p.named == 11100000 + 2 + 500 + 50 + 1); // k is 4 as it's asked, and 5 after k++
        PURR_CHECK(p.parted == 38453);
        PURR_CHECK(p.unnamed == 20101);
        PURR_CHECK(p.asked == 101);
        PURR_CHECK(p.loud == 4 + 3 + 10); // Each `Loud +=` once, and nothing by the calls that C# leaves out
        PURR_CHECK(p.last == 10);
        PURR_CHECK(p.over == 8 + 80 + 5); // 5 + 1, up to the next that 4 divides. The second list has 2 numbers, and 3 more
    }
    PURR_CHECK(found);
    PURR_CHECK(world.Toll.paid == 6); // 2 a tick
    purr_world_free(&world);
}
