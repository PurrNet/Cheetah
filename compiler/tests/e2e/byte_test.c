#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_world copy;
static purr_entity THING;

PURR_TEST(byte_integer_arguments_run_in_local_code)
{
    purr_local local = {0};
    purr_views views = {0};
    purr_local_init(&local);
    purr_frame(NULL, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.IntegerResults.sent && local.IntegerResults.handled == 2);
    PURR_CHECK(local.IntegerResults.cells == 4); // A grid 2 by 2, its sides a byte each
    purr_session_request request;
    purr_start start;
    uint32_t requests = 0;
    while (purr_local_take_request(&local, &request, &start)) {
        PURR_CHECK(request.port == 2);
        requests++;
    }
    PURR_CHECK(requests > 0);
    purr_local_free(&local);
}

PURR_TEST(byte_fields_lists_arithmetic_and_conversions)
{
    PURR_CHECK(sizeof(Octets) == 3);
    PURR_CHECK(sizeof(Controls) == 2);
    PURR_CHECK(sizeof(CompactCode) == 1 && CompactCode_Maximum == 255);
    PURR_CHECK(BytePhases_Prepare == 1 && BytePhases_Advance == 64);
    purr_world_init(&world, 1.0f);
    THING = purr_entity_in_slot(&world.entities, 1);
    PURR_REQUIRE(purr_has_Bytes(&world, THING));
    const Bytes initial = purr_get_Bytes(&world, THING);
    PURR_CHECK(initial.packed.a == 1 && initial.packed.b == 131 && initial.packed.c == 52);
    const uint8_t *first = purr_list_at(initial.content, 0, 1);
    const uint8_t *second = purr_list_at(initial.content, 1, 1);
    PURR_REQUIRE(first && second);
    PURR_CHECK(second == first + 1 && first[0] == 0 && first[1] == 128 && first[2] == 255);
    purr_world_set_input(&world, purr_player_from_index(0), (Controls){255, 255});
    purr_world_tick(&world);
    const Bytes b = purr_get_Bytes(&world, THING);
    PURR_CHECK(b.value == 255 && b.fromLong == 188 && b.fromFloat == 1);
    PURR_CHECK(b.fromNaN == 0 && b.fromNegative == 255 && b.fromSaturated == 255);
    PURR_CHECK(b.sum == 183 && b.negative == -131 && b.complement == -2);
    PURR_CHECK(b.wide == 134 && b.real == 131.0f && b.selected == 1 && b.sent == 129);
    PURR_CHECK(purr_list_count(b.content) == 6);
    PURR_CHECK(*(const uint8_t *)purr_list_at(b.content, 0, 1) == 199); // 255 + Clamp(255, 3, 200)
    PURR_CHECK(*(const uint8_t *)purr_list_at(b.content, 1, 1) == 0);
    const purr_str text = purr_text_read(&world.heap, b.text);
    PURR_CHECK(text.bytes == 6 && memcmp(text.ptr, "255 83", 6) == 0);
    PURR_REQUIRE(purr_list_count(world.Cells.content) == 17000);
    PURR_CHECK(*(const uint8_t *)purr_list_at(world.Cells.content, 255, 1) == 0);
    PURR_CHECK(*(const uint8_t *)purr_list_at(world.Cells.content, 16999, 1) == (uint8_t)(16999 + 1));
    purr_world_free(&world);
}

PURR_TEST(byte_input_has_eight_bits_and_round_trips_deltas)
{
    uint8_t bytes[32];
    Controls previous = {255, 0};
    for (int i = 0; i < 256; i++) {
        const Controls in = {(uint8_t)i, (uint8_t)(255 - i)};
        Controls out = {0};
        const uint32_t size = purr_game_api.write_input(&in, bytes, sizeof bytes);
        PURR_REQUIRE(size == 2 && purr_game_api.read_input(bytes, size, &out));
        PURR_CHECK(memcmp(&in, &out, sizeof in) == 0);
        const uint32_t delta = purr_game_api.write_input_delta(&in, &previous, bytes, sizeof bytes);
        PURR_REQUIRE(delta > 0 && purr_game_api.read_input_delta(bytes, delta, &previous, &out));
        PURR_CHECK(memcmp(&in, &out, sizeof in) == 0);
        previous = in;
    }
}

PURR_TEST(byte_snapshots_pack_and_hash_deterministically)
{
    purr_world_init(&world, 1.0f);
    THING = purr_entity_in_slot(&world.entities, 1);
    purr_world_tick(&world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *packed = malloc(size);
    PURR_REQUIRE(packed);
    PURR_REQUIRE(purr_world_pack(&world, packed, size) == size);
    purr_world_init(&copy, 1.0f);
    PURR_REQUIRE(purr_world_unpack(&copy, packed, size));
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&copy));
    for (int i = 0; i < 5; i++) {
        purr_world_tick(&world);
        purr_world_tick(&copy);
        PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&copy));
    }
    free(packed);
    purr_world_free(&copy);
    purr_world_free(&world);
}
