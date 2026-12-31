#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_constants)
{
    static purr_world world, before;
    purr_world_init(&world, 1.0f);
    purr_world_init(&before, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.steps == 3 && world.Seen.same == 8 && world.Seen.total == 16 && world.Seen.last == 8);
    PURR_CHECK(world.Seen.alone == 3);
    PURR_CHECK(world.Seen.first == 4 && world.Seen.parts == 2);
    PURR_CHECK(world.Seen.sword == 10 && world.Seen.shield == 1 + 7 && world.Seen.none == 0 && world.Seen.row == 9);
    purr_world_copy(&before, &world);
    const uint64_t hash = purr_world_hash(&world);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    PURR_CHECK(world.Seen.steps == 4 && world.Seen.same == 13 && world.Seen.total == 29);
    PURR_CHECK(world.Seen.last == 8); // What the build worked out
    PURR_CHECK(world.Seen.first == 5 && world.Seen.parts == 3);
    PURR_CHECK(world.Seen.sword == 11 && world.Seen.shield == 8 && world.Seen.row == 100);
    const uint64_t after = purr_world_hash(&world);
    PURR_CHECK(after != hash);

    // Back, and on again
    purr_world_copy(&world, &before);
    PURR_CHECK(purr_world_hash(&world) == hash);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    PURR_CHECK(purr_world_hash(&world) == after);

    // ...and as another machine gets it
    static uint8_t bytes[1 << 16];
    const uint32_t size = purr_world_pack(&before, bytes, sizeof bytes);
    static purr_world joined;
    PURR_REQUIRE(size > 0 && size <= sizeof bytes && purr_world_unpack(&joined, bytes, size));
    PURR_CHECK(purr_world_hash(&joined) == hash);
    for (int i = 0; i < 4; i++) purr_world_tick(&joined);
    PURR_CHECK(purr_world_hash(&joined) == after);
    purr_world_free(&joined);
    purr_world_free(&before);
    purr_world_free(&world);
}
