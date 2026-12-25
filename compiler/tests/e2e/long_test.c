#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/math.h"
#include "purr_test.h"

static purr_world world;

static purr_entity THING;

PURR_TEST(long_fields_and_arithmetic_wrap)
{
    purr_world_init(&world, 1.0f);
    THING = purr_entity_in_slot(&world.entities, 1);
    PURR_REQUIRE(purr_has_Tally(&world, THING));
    PURR_CHECK(purr_get_Tally(&world, THING).bits == 4294967295LL);
    PURR_CHECK(purr_get_Tally(&world, THING).ledger.balance == 500000000000LL);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    const Tally t = purr_get_Tally(&world, THING);
    PURR_CHECK(t.total == 105); // ((0 + 7) * 2 + 1, three times over
    PURR_CHECK(t.wrapped == INT64_MIN + 2); // The largest long plus 3 wraps around
    PURR_CHECK(t.ledger.entries == 3);
    PURR_CHECK(t.ledger.balance == 470000000000LL);
    PURR_CHECK(purr_list_count(t.history) == 3);
    purr_world_free(&world);
}

PURR_TEST(long_operators_and_conversions)
{
    purr_world_init(&world, 1.0f);
    THING = purr_entity_in_slot(&world.entities, 1);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    const Results r = purr_get_Results(&world, THING);
    PURR_CHECK(r.sum == 3000000007LL);
    PURR_CHECK(r.product == 9000000000000000000LL);
    PURR_CHECK(r.quotient == 3000000000LL);
    PURR_CHECK(r.zero == 0);
    PURR_CHECK(r.remainder == 4);
    PURR_CHECK(r.shifted == 1099511627776LL);
    PURR_CHECK(r.rightShifted == -4);
    PURR_CHECK(r.masked == (int64_t)(9000000000000000000ull & 0xFFFFFFFFull));
    PURR_CHECK(r.negated == -3000000000LL);
    PURR_CHECK(r.smallest == INT64_MIN);
    PURR_CHECK(r.fromFloat == (int64_t)1e15f);
    PURR_CHECK(r.saturated == INT64_MAX);
    PURR_CHECK(r.fromNaN == 0);
    PURR_CHECK(r.fromEnum == 70000);
    PURR_CHECK(r.truncated == (int32_t)(uint32_t)3000000000u); // The low 32 bits: -1294967296
    PURR_CHECK(r.widened == 3000000000.0f);
    PURR_CHECK(r.rankOrder == 0);
    PURR_CHECK(r.clamped == 7);
    PURR_CHECK(r.largest == 3000000000LL);
    PURR_CHECK(r.hash == purr_hash_l(3000000000LL));
    PURR_CHECK(r.hash >= 0);
    PURR_CHECK(r.ordered);
    PURR_CHECK(r.equal);
    PURR_CHECK(r.hex == INT64_MAX);
    PURR_CHECK(r.ticks == 2 + 100); // The last tick, and the switch's first case
    char expected[128];
    snprintf(expected, sizeof expected, "3000000000 -003000000000 %llX 3000000007",
             (unsigned long long)(9000000000000000000ull & 0xFFFFFFFFull));
    const purr_str text = purr_text_read(&world.heap, r.text);
    PURR_CHECK(text.bytes == (int32_t)strlen(expected) && memcmp(text.ptr, expected, (size_t)text.bytes) == 0);
    purr_world_free(&world);
}

PURR_TEST(long_inputs_are_bounded_and_read)
{
    purr_world_init(&world, 1.0f);
    THING = purr_entity_in_slot(&world.entities, 1);
    const Controls in = {.bid = 5000000000LL, .bounded = 2000000000000LL}; // bounded clamps to a trillion
    purr_world_set_input(&world, purr_player_from_index(0), in);
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Results(&world, THING).ticks == 100 + 5000000000LL + 1000000000000LL);
    purr_world_free(&world);
}

// Longs go over the network as 64-bit varints, and as deltas by how much they
// changed: every value comes back bit for bit, the extremes included.
PURR_TEST(long_inputs_pack_and_come_back)
{
    static const int64_t values[] = {0, 1, -1, 127, -128, 3000000000LL, -3000000000LL, INT64_MAX, INT64_MIN, INT64_MIN + 1};
    uint8_t bytes[256];
    Controls previous = {.bid = 5, .bounded = -5};
    for (size_t i = 0; i < sizeof values / sizeof values[0]; i++) {
        const Controls in = {.bid = values[i], .bounded = values[(i + 3) % (sizeof values / sizeof values[0])]};
        Controls out = {0};
        const uint32_t size = purr_game_api.write_input(&in, bytes, sizeof bytes);
        PURR_REQUIRE(size > 0 && purr_game_api.read_input(bytes, size, &out));
        PURR_CHECK(out.bid == in.bid && out.bounded == in.bounded);
        memset(&out, 0, sizeof out);
        const uint32_t delta = purr_game_api.write_input_delta(&in, &previous, bytes, sizeof bytes);
        PURR_REQUIRE(delta > 0 && purr_game_api.read_input_delta(bytes, delta, &previous, &out));
        PURR_CHECK(out.bid == in.bid && out.bounded == in.bounded);
        previous = in;
    }
    // A small change takes little: a bit for each field and a byte for the difference
    const Controls a = {.bid = 1000000000000LL, .bounded = 7};
    const Controls b = {.bid = 1000000000003LL, .bounded = 7};
    PURR_CHECK(purr_game_api.write_input_delta(&b, &a, bytes, sizeof bytes) <= 2);
}
