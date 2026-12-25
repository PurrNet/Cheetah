#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world, previous, restored;
static purr_local local;
static purr_views views;
static purr_entity ITEM;

double DoubleIdentity(double value) { return value; }
purr_double3 DoubleVectorIdentity(purr_double3 value) { return value; }
void DoubleOut(double *value) { *value = 1000000000.125; }

PURR_TEST(double_arithmetic_and_containers_retain_precision)
{
    purr_world_init(&world, 1.0f);
    ITEM = purr_entity_in_slot(&world.entities, 1);
    purr_world_tick(&world);
    PURR_CHECK(world.Results.ticks == 1);
    PURR_CHECK(world.Results.difference == 0.125);
    PURR_CHECK(world.Results.sum == 2.25 && world.Results.product == 4.5 && world.Results.quotient == 2.25);
    PURR_CHECK(world.Results.dot == 32.0 && world.Results.length == 5.0);
    PURR_CHECK(world.Results.saturatedInt == INT32_MAX && world.Results.saturatedLong == INT64_MIN && world.Results.fromNaN == 0);
    PURR_CHECK(world.Results.normalized.y == 3.0 * (1.0 / 5.0));
    PURR_CHECK(world.Results.reflected.y == 2.0 && world.Results.crossPair.x == -3.0);
    PURR_CHECK(world.Results.render.x == .125f && world.Results.render.y == .25f);
    const purr_str text = purr_text_read(&world.heap, world.Results.text);
    PURR_CHECK(purr_str_eq(text, purr_str_from_cstr("1000000000.125 (1.25, -2.50) 1.25000000000000000")));
    PURR_CHECK(sizeof(Measurement) == 32 && _Alignof(Measurement) == 8);
    purr_world_free(&world);
}

PURR_TEST(double_snapshots_packing_projection_and_interpolation)
{
    purr_world_init(&world, 1.0f);
    ITEM = purr_entity_in_slot(&world.entities, 1);
    purr_world_tick(&world);
    purr_world_copy(&previous, &world);
    const uint64_t before = purr_world_hash(&previous);
    for (int i = 0; i < 8; i++) purr_world_tick(&world);
    const uint64_t after = purr_world_hash(&world);
    PURR_CHECK(world.Results.taskValue == 1000000000.375);
    PURR_CHECK(purr_world_hash(&previous) == before);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes && purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&restored, bytes, size));
    PURR_CHECK(purr_world_hash(&restored) == after);
    free(bytes);
    purr_world_free(&restored);
    purr_world_copy(&restored, &previous);
    for (int i = 0; i < 8; i++) purr_world_tick(&restored);
    PURR_CHECK(purr_world_hash(&restored) == after);
    purr_world_free(&restored);
    const purr_player_id recipient = purr_player_from_index(0);
    uint32_t projected_size = 0;
    bytes = purr_game_api.client_state(&world, recipient, &projected_size);
    PURR_REQUIRE(bytes && projected_size && purr_game_api.load_client_state(&restored, bytes, projected_size));
    PURR_CHECK(purr_game_api.client_hash(&world, recipient) == purr_game_api.client_hash(&restored, recipient));
    PURR_CHECK(purr_get_Position64(&restored, ITEM).position.x == purr_get_Position64(&world, ITEM).position.x);
    free(bytes);
    purr_local_init(&local);
    purr_frame(&world, &previous, .5f, NULL, NULL, 1.0f, &local, &views);
    const Position64 current = purr_get_Position64(&world, ITEM);
    const Position64 old = purr_get_Position64(&previous, ITEM);
    PURR_CHECK(local.Display.position.x == old.position.x + .5 * (current.position.x - old.position.x));
    PURR_CHECK(local.Display.matrix.c0.x == old.matrix.c0.x + .5 * (current.matrix.c0.x - old.matrix.c0.x));
    PURR_CHECK(purr_get_Position64(&restored, ITEM).transform.c3.x == 1000000000.125);
    PURR_CHECK(purr_world_hash(&world) == after && purr_world_hash(&previous) == before);
    purr_local_free(&local);
    purr_world_free(&previous);
    purr_world_free(&restored);
    purr_world_free(&world);
}

PURR_TEST(double_commands_keep_scalar_and_vector_payload_bits)
{
    purr_world_init(&world, 1.0f);
    ITEM = purr_entity_in_slot(&world.entities, 1);
    purr_world_tick(&world);
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, false, false, "");
    local.Display.submit = true;
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    uint32_t size = 0, channel = 123;
    const uint8_t *bytes = purr_local_command(&local, 0, &size);
    PURR_REQUIRE(bytes && size && purr_game_api.check_command(bytes, size, &channel));
    PURR_CHECK(channel == 0);
    for (uint32_t cut = 0; cut < size; cut++) PURR_CHECK(!purr_game_api.check_command(bytes, cut, &channel));
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, 1, bytes, size));
    purr_world_tick(&world);
    PURR_CHECK(world.Results.commandValue == 1000000000.125);
    PURR_CHECK(world.Results.destination.x == 1000000000.25 && world.Results.destination.y == .5);
    purr_local_free(&local);
    purr_world_free(&world);
}

PURR_TEST(double_inputs_pack_exactly_and_repair_nonfinite_values)
{
    uint8_t bytes[256];
    static const uint64_t patterns[] = {0, UINT64_C(0x8000000000000000), 1, UINT64_C(0x000FFFFFFFFFFFFF),
        UINT64_C(0x0010000000000000), UINT64_C(0x7FEFFFFFFFFFFFFF), UINT64_C(0x3FF0000000000001),
        UINT64_C(0x7FF0000000000000), UINT64_C(0xFFF0000000000000), UINT64_C(0x7FF8123456789ABC)};
    Controls base = {0};
    for (size_t i = 0; i < sizeof patterns / sizeof patterns[0]; i++) {
        Controls in = {0}, out = {0};
        in.amount = purr_d_from_bits(patterns[i]);
        in.direction = purr_d3(in.amount, -in.amount, 3.25);
        in.samples.at[0] = in.amount;
        in.matrix.c0.x = in.amount;
        in.matrix.c1.y = -in.amount;
        uint32_t size = purr_game_api.write_input(&in, bytes, sizeof bytes);
        PURR_REQUIRE(size && purr_game_api.read_input(bytes, size, &out));
        PURR_CHECK(purr_d_bits(out.amount) == patterns[i]);
        PURR_CHECK(memcmp(&in.direction, &out.direction, sizeof in.direction) == 0);
        PURR_CHECK(memcmp(&in.matrix, &out.matrix, sizeof in.matrix) == 0);
        size = purr_game_api.write_input_delta(&in, &base, bytes, sizeof bytes);
        PURR_REQUIRE(size && purr_game_api.read_input_delta(bytes, size, &base, &out));
        PURR_CHECK(purr_d_bits(out.amount) == patterns[i]);
        PURR_CHECK(purr_d_bits(out.samples.at[0]) == patterns[i]);
        PURR_CHECK(memcmp(&in.matrix, &out.matrix, sizeof in.matrix) == 0);
        base = in;
    }
    purr_world_init(&world, 1.0f);
    ITEM = purr_entity_in_slot(&world.entities, 1);
    Controls in = {0};
    in.amount = purr_d_from_bits(UINT64_C(0x7FF8123456789ABC));
    in.matrix.c0.x = in.amount;
    in.direction = purr_d3(1e300, -1e300, purr_d_from_bits(UINT64_C(0x7FF0000000000000)));
    purr_world_set_input(&world, purr_player_from_index(0), in);
    purr_world_tick(&world);
    PURR_CHECK(world.Results.input == 10.125);
    PURR_CHECK(world.Results.matrixInput == 1.0);
    purr_world_free(&world);
}
