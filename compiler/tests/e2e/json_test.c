#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool is(const purr_str s, const char *expected)
{
    return s.bytes == (int32_t)strlen(expected) && memcmp(s.ptr, expected, strlen(expected)) == 0;
}

PURR_TEST(json_all_checks_pass)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Results(&world, purr_entity_in_slot(&world.entities, 1)));
    const Results r = purr_get_Results(&world, purr_entity_in_slot(&world.entities, 1));
    if (r.firstFailure) printf("    check %d failed\n", (int)r.firstFailure);
    PURR_CHECK(r.checks == 90);
    PURR_CHECK(r.passed == r.checks);
    PURR_CHECK(purr_scratch_mark() == 0); // Every run cleared what it made
    purr_world_free(&world);
}

// What the match read is the world's own, in its heap: the bits a float was
// read as, the text and the lists, through a copy, the world as bytes, and a
// tick more on each. The hash is every platform's.
PURR_TEST(json_reads_the_same_bits_everywhere)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    const Kept kept = purr_get_Kept(&world, purr_entity_in_slot(&world.entities, 1));
    static const uint32_t floats[] = {
        0x00000000u, 0x80000000u, 0x3F800000u, 0x3DCCCCCDu, 0x40490FDBu, 0x4B800000u, 0x00000001u,
        0x00000000u, 0x00000001u, 0x7F7FFFFFu, 0x00800000u, 0x007FFFFFu, 0x7F7FFFFFu, 0x42C80000u,
        0x00000000u, 0x3DFCD6EAu, 0x00000001u, 0x5A000001u, 0x3F800001u, 0x3F800002u, 0x3F800002u,
    };
    PURR_REQUIRE(purr_list_read_count(&world.heap, kept.floats) == (int32_t)(sizeof floats / sizeof floats[0]));
    for (int32_t i = 0; i < (int32_t)(sizeof floats / sizeof floats[0]); i++) {
        uint32_t bits;
        memcpy(&bits, purr_list_read(&world.heap, kept.floats, i, sizeof(float)), sizeof bits);
        if (bits != floats[i]) printf("    float %d is 0x%08" PRIX32 ", expected 0x%08" PRIX32 "\n", (int)i, bits, floats[i]);
        PURR_CHECK(bits == floats[i]);
    }
    PURR_CHECK(is(purr_text_read(&world.heap, kept.numbers),
                  "{\"floats\":[0,-0,1,0.1,3.1415927,16777216,1E-45,0,1E-45,3.4028235E+38,1.1754944E-38,1.1754942E-38,"
                  "3.4028235E+38,100,0,0.12345679,1E-45,9007200000000000,1.0000001,1.0000002,1.0000002],"
                  "\"longs\":[9223372036854775807,-9223372036854775808,1000000000000000000,12],\"bytes\":[0,255]}"));
    PURR_CHECK(is(purr_text_read(&world.heap, kept.info.name), "Lobby \"one\""));
    PURR_CHECK(purr_list_read_count(&world.heap, kept.pieces) == 2 && purr_list_read_count(&world.heap, kept.bytes) == 10);

    purr_world copy = {0};
    purr_world_copy(&copy, &world);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes && purr_world_pack(&world, bytes, size) == size);
    purr_world restored = {0};
    PURR_REQUIRE(purr_world_unpack(&restored, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&restored) == purr_world_hash(&world));
    purr_world_tick(&world);
    purr_world_tick(&restored);
    purr_world_tick(&copy);
    const uint64_t hash = purr_world_hash(&world);
    PURR_CHECK(purr_world_hash(&restored) == hash && purr_world_hash(&copy) == hash);
    if (hash != JSON_HASH) printf("    world: hash is %" PRIu64 "ull, expected %" PRIu64 "ull\n", hash, (uint64_t)JSON_HASH);
    PURR_CHECK(hash == JSON_HASH);
    purr_world_free(&restored);
    purr_world_free(&copy);
    purr_world_free(&world);
}
