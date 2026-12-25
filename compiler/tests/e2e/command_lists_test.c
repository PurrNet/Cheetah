#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// Commands holding lists of values other than bytes:
// what goes on the wire and comes back, what's repaired and bounded, what a
// hostile count gets, and a big one in chunks through a session.

static purr_world world;
static purr_local local;
static purr_views views;
static purr_devices devices;
static purr_entity first;

static void start(void)
{
    purr_world_init(&world, 1.0f / 60.0f);
    first = purr_entity_in_slot(&world.entities, 1);
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, false, false, "");
    local.UI.target = first;
}

static void finish(void)
{
    purr_local_free(&local);
    purr_world_free(&world);
}

static void frame(void)
{
    purr_views_begin(&views, &devices);
    purr_frame(&world, NULL, 1, &world, NULL, 1.0f, &local, &views);
}

// The oldest command waiting, as a copy to free(), checked as the server would
static uint8_t *take(uint32_t *size)
{
    const uint8_t *data = purr_local_command(&local, 0, size);
    PURR_CHECK(data && *size > 0);
    if (!data) return NULL;
    uint8_t *copy = malloc(*size + 1u);
    memcpy(copy, data, *size);
    uint32_t channel = 7;
    PURR_CHECK(purr_game_api.check_command(copy, *size, &channel));
    PURR_CHECK(channel == 0);
    purr_local_command_sent(&local, 0);
    return copy;
}

static int32_t count_of(const purr_list l)
{
    return purr_list_read_count(&world.heap, l);
}

static int32_t int_at(const purr_list l, const int32_t i)
{
    const int32_t *v = purr_list_read(&world.heap, l, i, sizeof(int32_t));
    return v ? *v : INT32_MIN;
}

static Slot slot_at(const purr_list l, const int32_t i)
{
    const Slot *v = purr_list_read(&world.heap, l, i, sizeof(Slot));
    return v ? *v : (Slot){0};
}

PURR_TEST(command_lists_go_over_the_wire_and_land_in_the_match)
{
    start();
    local.UI.send = true;
    frame();
    uint32_t size = 0;
    uint8_t *bytes = take(&size);
    PURR_REQUIRE(bytes);
    PURR_CHECK(size < PURR_COMMAND_BYTES); // A small one still fits a datagram
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, 1, bytes, size));
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.calls == 1);
    // [Clamp(0, 20)] bounds each element
    const int32_t attributes[] = {3, 20, 0, 7, 20, 6};
    PURR_REQUIRE(count_of(world.Seen.attributes) == 6);
    for (int32_t i = 0; i < 6; i++) PURR_CHECK(int_at(world.Seen.attributes, i) == attributes[i]);
    // Structs: each field as it was sent, defaults where none was, and the struct's own bounds
    PURR_REQUIRE(count_of(world.Seen.slots) == 2);
    const Slot a = slot_at(world.Seen.slots, 0), b = slot_at(world.Seen.slots, 1);
    PURR_CHECK(a.level == 4 && a.weight == 2.5f && a.kind == Kind_Heavy && a.locked && a.at.x == 1 && a.at.y == 2);
    PURR_CHECK(b.level == 9 && b.weight == 1.0f && b.kind == Kind_Light && !b.locked && b.at.x == 0 && b.at.y == 0);
    PURR_REQUIRE(count_of(world.Seen.weights) == 2);
    const float *w0 = purr_list_read(&world.heap, world.Seen.weights, 0, sizeof(float));
    const float *w1 = purr_list_read(&world.heap, world.Seen.weights, 1, sizeof(float));
    PURR_CHECK(w0 && w1 && *w0 == 0.5f && *w1 == -1.25f);
    PURR_REQUIRE(count_of(world.Seen.kinds) == 3);
    const Kind *k1 = purr_list_read(&world.heap, world.Seen.kinds, 1, sizeof(Kind));
    PURR_CHECK(k1 && *k1 == Kind_Light);
    // A list in a struct, beside text
    PURR_REQUIRE(count_of(world.Seen.picks) == 3);
    PURR_CHECK(int_at(world.Seen.picks, 0) == 5 && int_at(world.Seen.picks, 2) == 7);
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, world.Seen.name)), "scout") == 0);
    PURR_REQUIRE(count_of(world.Seen.marks) == 1);
    const purr_entity *mark = purr_list_read(&world.heap, world.Seen.marks, 0, sizeof(purr_entity));
    PURR_CHECK(mark && purr_entity_equal(*mark, first));
    PURR_CHECK(world.Seen.extra == 4); // A List<int>? with a value
    PURR_CHECK(world.Seen.pairs == 33); // An array of lists
    // The match's lists are its own: the world copies, packs and hashes them as any
    purr_world copy = {0};
    purr_world_copy(&copy, &world);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    purr_world_free(&copy);
    free(bytes);
    finish();
}

PURR_TEST(command_lists_cut_short_or_with_bytes_after_are_refused)
{
    start();
    local.UI.send = true;
    frame();
    uint32_t size = 0;
    uint8_t *bytes = take(&size);
    PURR_REQUIRE(bytes);
    for (uint32_t n = 0; n < size; n++) PURR_CHECK(!purr_game_api.check_command(bytes, n, NULL));
    bytes[size] = 0;
    PURR_CHECK(!purr_game_api.check_command(bytes, size + 1u, NULL));
    PURR_CHECK(!purr_game_api.command(&world, purr_player_from_index(0), 0, 1, bytes, size - 1u));
    PURR_CHECK(purr_game_api.command_sequence(&world, purr_player_from_index(0), 0) == 0);
    free(bytes);
    finish();
}

// A command written by hand, as a hostile client could: its type and target,
// then `attributes` (`count` ints of `value`), one slot with what's given, and
// two weights; everything after empty
static uint32_t hand_written(uint8_t *out, const uint32_t capacity, const uint32_t type, const uint32_t count, const int32_t value,
                             const int32_t level, const float weight, const int32_t kind, const float x)
{
    purr_bits b = {out, capacity, 0, false};
    purr_bits_put(&b, type, 16);
    purr_bits_put(&b, 0, 32);
    purr_bits_put(&b, 0, 32);
    purr_bits_put(&b, 0, 32);
    purr_bits_put(&b, 0, 32);
    purr_bits_put_varint(&b, count); // attributes
    for (uint32_t i = 0; i < count && !b.overflow; i++) purr_bits_put_varint(&b, purr_zigzag(value));
    purr_bits_put_varint(&b, 1); // slots: one
    purr_bits_put_varint(&b, purr_zigzag(level));
    purr_bits_put_f32(&b, weight);
    purr_bits_put_varint(&b, purr_zigzag(kind));
    purr_bits_put_bool(&b, true);
    purr_bits_put_f32(&b, x);
    purr_bits_put_f32(&b, 2.0f);
    purr_bits_put_varint(&b, 2); // weights: NaN and 3
    purr_bits_put_f32(&b, NAN);
    purr_bits_put_f32(&b, 3.0f);
    purr_bits_put_varint(&b, 1); // kinds: one no member has
    purr_bits_put_varint(&b, purr_zigzag(5));
    purr_bits_put_varint(&b, 0); // loadout.picks
    purr_bits_put(&b, 0, 16);    // loadout.name
    purr_bits_put_varint(&b, 0); // marks
    purr_bits_put_bool(&b, false); // extra: none
    purr_bits_put_varint(&b, 0); // pairs
    purr_bits_put_varint(&b, 0);
    return purr_bits_end(&b);
}

static uint32_t enlist_type(void)
{
    start();
    local.UI.send = true;
    frame();
    uint32_t size = 0;
    uint8_t *bytes = take(&size);
    const uint32_t type = bytes ? (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8u) : 0u;
    free(bytes);
    finish();
    return type;
}

PURR_TEST(command_lists_repair_nonfinite_floats_and_unknown_enums_before_the_handler)
{
    const uint32_t type = enlist_type();
    start();
    uint8_t bytes[256];
    const uint32_t size = hand_written(bytes, sizeof bytes, type, 2, -50, 99, NAN, 77, INFINITY);
    PURR_REQUIRE(size > 0);
    PURR_REQUIRE(purr_game_api.check_command(bytes, size, NULL));
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, 1, bytes, size));
    purr_world_tick(&world);
    PURR_REQUIRE(world.Seen.calls == 1);
    PURR_REQUIRE(count_of(world.Seen.attributes) == 2);
    PURR_CHECK(int_at(world.Seen.attributes, 0) == 0 && int_at(world.Seen.attributes, 1) == 0); // Clamped
    const Slot s = slot_at(world.Seen.slots, 0);
    PURR_CHECK(s.level == 9);                         // [Clamp(0, 9)]
    PURR_CHECK(s.weight == 1.0f);                     // NaN: the field's default
    PURR_CHECK(s.kind == Kind_Light);                 // No member: the field's default
    PURR_CHECK(s.at.x == 0.0f && s.at.y == 2.0f);     // Infinite: the field's default
    const float *w0 = purr_list_read(&world.heap, world.Seen.weights, 0, sizeof(float));
    const float *w1 = purr_list_read(&world.heap, world.Seen.weights, 1, sizeof(float));
    PURR_CHECK(w0 && w1 && *w0 == 0.0f && *w1 == 3.0f);
    const Kind *kind = purr_list_read(&world.heap, world.Seen.kinds, 0, sizeof(Kind));
    PURR_CHECK(kind && *kind == Kind_Light); // Kind has no 0: its first member
    PURR_CHECK(world.Seen.extra == -1 && world.Seen.pairs == 0);
    finish();
}

PURR_TEST(command_lists_refuse_counts_their_bits_cant_hold)
{
    const uint32_t type = enlist_type();
    start();
    // A count far past what's there, which would otherwise make a list that big
    uint8_t bytes[64];
    purr_bits b = {bytes, sizeof bytes, 0, false};
    purr_bits_put(&b, type, 16);
    purr_bits_put(&b, 0, 32);
    purr_bits_put(&b, 0, 32);
    purr_bits_put(&b, 0, 32);
    purr_bits_put(&b, 0, 32);
    purr_bits_put_varint(&b, 1000000);
    for (int i = 0; i < 8; i++) purr_bits_put_varint(&b, 1);
    uint32_t size = purr_bits_end(&b);
    PURR_CHECK(!purr_game_api.check_command(bytes, size, NULL));
    // ...past the limit, and the most a varint says
    b = (purr_bits){bytes, sizeof bytes, 0, false};
    purr_bits_put(&b, type, 16);
    purr_bits_put(&b, 0, 32);
    purr_bits_put(&b, 0, 32);
    purr_bits_put(&b, 0, 32);
    purr_bits_put(&b, 0, 32);
    purr_bits_put_varint(&b, UINT32_MAX);
    size = purr_bits_end(&b);
    PURR_CHECK(!purr_game_api.check_command(bytes, size, NULL));
    PURR_CHECK(!purr_game_api.command(&world, purr_player_from_index(0), 0, 1, bytes, size));
    PURR_CHECK(world.Seen.calls == 0);
    finish();
}

PURR_TEST(command_lists_a_big_one_goes_in_chunks_through_a_session)
{
    start();
    enum { BIG = 200000 };
    double now = 0;
    purr_loopback *net = purr_loopback_create(7733);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03, .jitter = 0.01, .loss = 0.05});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
                                               .transports = {purr_loopback_endpoint(net, 1)}}, now);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
                                               .transport = purr_loopback_endpoint(net, 2),
                                               .server = purr_loopback_address(1), .lead = 2}, now);
    for (int i = 0; i < 120; i++) {
        now += 1.0 / 60;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
    }
    PURR_REQUIRE(purr_client_status_of(client).state == PURR_SESSION_CONNECTED);
    local.UI.big = BIG;
    frame();
    uint32_t size = 0;
    uint8_t *bytes = take(&size);
    PURR_REQUIRE(bytes);
    PURR_CHECK(size > PURR_COMMAND_BYTES && size < BIG + 64u); // Each element under 64: a byte
    PURR_REQUIRE(purr_client_send_command(client, bytes, size));
    free(bytes);
    const purr_world *authoritative = purr_server_world(server);
    for (int i = 0; i < 1200 && authoritative->Seen.calls == 0; i++) {
        now += 1.0 / 60;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
    }
    PURR_REQUIRE(authoritative->Seen.calls == 1);
    for (int i = 0; i < 120; i++) {
        now += 1.0 / 60;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
    }
    const purr_world *verified = purr_client_verified_world(client);
    PURR_REQUIRE(verified && verified->Seen.calls == 1);
    const purr_world *worlds[] = {authoritative, verified};
    for (int k = 0; k < 2; k++) {
        const purr_heaps *heap = &worlds[k]->heap;
        const purr_list l = worlds[k]->Seen.attributes;
        PURR_REQUIRE(purr_list_read_count(heap, l) == BIG);
        int64_t sum = 0, expected = 0;
        for (int32_t i = 0; i < BIG; i++) {
            const int32_t *v = purr_list_read(heap, l, i, sizeof(int32_t));
            sum += v ? *v : -1000;
            expected += i % 21 > 20 ? 20 : i % 21;
        }
        PURR_CHECK(sum == expected);
    }
    PURR_CHECK(purr_client_status_of(client).resyncs == 0 && purr_client_status_of(client).world_resends == 0);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    finish();
}
