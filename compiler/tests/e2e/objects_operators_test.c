#include "game.h"
#include "purr_test.h"

// What C# gives for the same lines
PURR_TEST(objects_operators)
{
    static purr_world world, before, joined;
    purr_world_init(&world, 1.0f);
    purr_world_init(&before, 1.0f);
    purr_world_tick(&world);
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.first == 1406);
    purr_world_copy(&before, &world);
    uint64_t after = 0;
    for (int round = 0; round < 2; round++) { // ...and again, after a rollback
        for (int i = 0; i < 5; i++) purr_world_tick(&world);
        PURR_CHECK(world.Seen.second == 1425 && world.Seen.third == 110);
        PURR_CHECK(world.Seen.equal && world.Seen.unequal && world.Seen.less);
        PURR_CHECK(world.Seen.same == 78 && world.Seen.parts == 221);
        PURR_CHECK(world.Seen.inner == 79 && world.Seen.listed == 79);
        PURR_CHECK(world.Seen.item == 7 && world.Seen.lent == 4);
        PURR_CHECK(world.Seen.none && !world.Seen.nothing);
        PURR_CHECK(world.Seen.fee == 1210 && world.Seen.made == 32);
        if (round) PURR_CHECK(purr_world_hash(&world) == after);
        after = purr_world_hash(&world);
        if (!round) purr_world_copy(&world, &before);
    }
    static uint8_t bytes[1 << 16];
    const uint32_t size = purr_world_pack(&before, bytes, sizeof bytes);
    PURR_REQUIRE(size > 0 && size <= sizeof bytes && purr_world_unpack(&joined, bytes, size));
    for (int i = 0; i < 5; i++) purr_world_tick(&joined);
    PURR_CHECK(purr_world_hash(&joined) == after);
    purr_world_free(&joined);
    purr_world_free(&before);
    purr_world_free(&world);
}
