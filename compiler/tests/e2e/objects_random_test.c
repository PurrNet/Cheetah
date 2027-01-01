// Every program of objects_random.mjs, or of objects_own_random.mjs, says what the language it's from does: played on, played
// again from a copy, and by another machine that takes the match over
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world, before, joined;

PURR_TEST(random_programs_say_what_their_language_does)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_init(&before, 1.0f / 60.0f);
    for (int i = 0; i < 2; i++) purr_world_tick(&world); // They have run, and say what they end with after this
    purr_world_copy(&before, &world);
    for (int i = 0; i < 9; i++) purr_world_tick(&world);
    PURR_CHECK(world.AllSaid.wrong == 0);
    PURR_CHECK(world.AllSaid.right > 20 && world.AllSaid.right == world.AllSaid.programs);
    const uint64_t hash = purr_world_hash(&world);
    purr_world_copy(&world, &before);
    for (int i = 0; i < 9; i++) purr_world_tick(&world);
    PURR_CHECK(purr_world_hash(&world) == hash);

    static uint8_t bytes[1 << 24];
    const uint32_t size = purr_world_pack(&before, bytes, sizeof bytes);
    PURR_REQUIRE(size > 0 && size <= sizeof bytes && purr_world_unpack(&joined, bytes, size));
    PURR_CHECK(purr_world_hash(&joined) == purr_world_hash(&before));
    for (int i = 0; i < 9; i++) purr_world_tick(&joined);
    PURR_CHECK(purr_world_hash(&joined) == hash);
    purr_world_free(&joined);
    purr_world_free(&before);
    purr_world_free(&world);
}
