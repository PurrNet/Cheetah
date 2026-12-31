#include <stdlib.h>
#include <string.h>

#include "purr/session.h"
#include "purr_test.h"

// Raw hostile peers exercise the public server boundary, including the state
// it must leave untouched when only a packet's final input is malformed.
typedef struct packet_world {
    uint32_t ticks, joins;
    uint8_t input;
} packet_world;

typedef struct packet_peer {
    purr_loopback *net;
    purr_server *server;
    purr_transport transport;
    purr_transport server_transport;
    purr_client *client;
    uint8_t data[PURR_NET_MTU];
    uint64_t cookie;
    uint32_t nonce;
    double now;
} packet_peer;

static void packet_start(void *world, float dt, const void *start, uint32_t seed)
{
    (void)dt; (void)start; (void)seed;
    memset(world, 0, sizeof(packet_world));
}

static void packet_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    ((packet_world *)world)->ticks++;
}

static void packet_copy(void *to, const void *from) { memcpy(to, from, sizeof(packet_world)); }
static uint64_t packet_hash(const void *world) { return purr_hash(world, sizeof(packet_world)); }

static uint32_t packet_pack(const void *world, uint8_t *out, uint32_t capacity)
{
    if (out && capacity >= sizeof(packet_world)) memcpy(out, world, sizeof(packet_world));
    return sizeof(packet_world);
}

static bool packet_unpack(void *world, const uint8_t *data, uint32_t size)
{
    if (size != sizeof(packet_world)) return false;
    memcpy(world, data, size);
    return true;
}

static uint8_t *packet_pack_delta(const void *world, const void *base, const uint8_t *need, uint32_t need_size,
                                   bool assets, uint32_t *size)
{
    (void)base; (void)need; (void)need_size; (void)assets;
    *size = sizeof(packet_world);
    uint8_t *data = malloc(*size);
    if (data) memcpy(data, world, *size);
    return data;
}

static bool packet_unpack_delta(void *world, const void *base, const uint8_t *data, uint32_t size)
{
    (void)base;
    return packet_unpack(world, data, size);
}

static void packet_join(void *world, purr_player_id player)
{
    (void)player;
    ((packet_world *)world)->joins++;
}

static void packet_leave(void *world, purr_player_id player) { (void)world; (void)player; }

static bool packet_read(const uint8_t *data, uint32_t size, void *input)
{
    if (size != 1 || data[0] == 255u) return false;
    *(uint8_t *)input = data[0];
    return true;
}

static bool packet_read_delta(const uint8_t *data, uint32_t size, const void *previous, void *input)
{
    (void)previous;
    return packet_read(data, size, input);
}

static uint32_t packet_write(const void *input, uint8_t *data, uint32_t capacity)
{
    if (!capacity) return 0;
    data[0] = *(const uint8_t *)input;
    return 1;
}

static void packet_set(void *world, purr_player_id player, const void *input)
{
    if (player.id == 1) ((packet_world *)world)->input = *(const uint8_t *)input;
}

static void packet_get(const void *world, uint32_t slot, void *input)
{
    *(uint8_t *)input = slot == 0 ? ((const packet_world *)world)->input : 0;
}

static bool packet_check(const uint8_t *data, uint32_t size, uint32_t *channel)
{
    if (size != 2000u) return false;
    for (uint32_t i = 0; i < size; i++) if (data[i] != 0xCCu) return false;
    if (channel) *channel = 0;
    return true;
}

static uint32_t packet_sequence(const void *world, purr_player_id player, uint32_t channel)
{
    (void)world; (void)player; (void)channel;
    return 0;
}

static bool packet_command(void *world, purr_player_id player, uint32_t channel, uint32_t sequence,
                           const uint8_t *data, uint32_t size)
{
    (void)world; (void)player; (void)channel; (void)sequence;
    return packet_check(data, size, NULL);
}

static const purr_game packet_game = {
    .hash = 1234, .world_size = sizeof(packet_world), .max_players = 1,
    .input_size = 1, .max_input_bytes = 1,
    .start = packet_start, .tick = packet_tick, .copy_world = packet_copy, .hash_world = packet_hash,
    .pack_world = packet_pack, .unpack_world = packet_unpack,
    .pack_delta = packet_pack_delta, .unpack_delta = packet_unpack_delta,
    .player_joined = packet_join, .player_left = packet_leave,
    .read_input = packet_read, .read_input_delta = packet_read_delta, .write_input = packet_write,
    .world_input = packet_get, .set_input = packet_set,
    .check_command = packet_check, .command_sequence = packet_sequence, .command = packet_command,
};

static uint64_t packet_session_tag(const uint64_t cookie, const uint32_t nonce)
{
    return cookie ^ purr_hash_end(PURR_HASH_START ^ ((uint64_t)nonce * 0x9E3779B97F4A7C15ull));
}

static purr_writer packet_begin(packet_peer *p, uint8_t type)
{
    purr_writer w = {p->data, sizeof p->data, 0, false, false};
    purr_write_u16(&w, 0x5449u);
    if (type == 1u || type == 2u || type == 3u || type == 16u) {
        purr_write_u8(&w, 42u); // PROTOCOL
        purr_write_u8(&w, type);
    } else {
        purr_write_u8(&w, (uint8_t)(0x80u | type));
        purr_write_u64(&w, packet_session_tag(p->cookie, p->nonce));
    }
    return w;
}

static void packet_send(packet_peer *p, const purr_writer *w)
{
    PURR_CHECK(!w->overflow);
    p->transport.send(p->transport.self, purr_loopback_address(1), w->data, w->size);
    purr_server_update(p->server, p->now);
}

static purr_writer packet_hello(packet_peer *p, uint32_t nonce, uint8_t flags)
{
    purr_writer w = packet_begin(p, 1); // HELLO
    purr_write_u64(&w, packet_game.hash);
    const uint8_t zero[32] = {0};
    purr_write_bytes(&w, zero, sizeof zero);
    purr_write_u32(&w, nonce);
    purr_write_u16(&w, 0);
    purr_write_u64(&w, p->cookie);
    purr_write_u8(&w, flags);
    purr_write_bytes(&w, zero, sizeof zero);
    purr_write_u16(&w, (uint16_t)PURR_NET_MTU); // The longest datagram its network carries
    return w;
}

static packet_peer packet_setup(void)
{
    packet_peer p = {.nonce = 123u};
    p.net = purr_loopback_create(1234);
    p.server = purr_server_create(&(purr_server_desc){.game = &packet_game, .wait_for_first = true,
        .transports = {purr_loopback_endpoint(p.net, 1)}}, 0);
    p.transport = purr_loopback_endpoint(p.net, 2);
    purr_writer w = packet_hello(&p, 123u, 0);
    packet_send(&p, &w);
    p.cookie = purr_server_cookie(p.server, (purr_player_id){1});
    return p;
}

static void packet_finish(packet_peer *p)
{
    if (p->client) purr_client_destroy(p->client);
    purr_server_destroy(p->server);
    purr_loopback_destroy(p->net);
}

static void packet_steps(packet_peer *p, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        p->now += 0.01;
        purr_loopback_set_time(p->net, p->now);
        purr_client_update(p->client, p->now);
        purr_server_update(p->server, p->now);
    }
}

static packet_peer packet_connected_client(void)
{
    packet_peer p = {0};
    p.net = purr_loopback_create(1234);
    p.server_transport = purr_loopback_endpoint(p.net, 1);
    p.server = purr_server_create(&(purr_server_desc){.game = &packet_game, .wait_for_first = true,
        .transports = {p.server_transport}}, 0);
    p.transport = purr_loopback_endpoint(p.net, 2);
    p.client = purr_client_create(&(purr_client_desc){.game = &packet_game,
        .transport = p.transport, .server = purr_loopback_address(1)}, 0);
    purr_client_update(p.client, 0);
    purr_address from;
    const uint32_t size = p.server_transport.receive(p.server_transport.self, &from, p.data, sizeof p.data);
    PURR_CHECK(size > 48u && p.data[3] == 1u);
    purr_reader r = {p.data, size, 44u, false};
    p.nonce = purr_read_u32(&r);
    p.transport.send(p.transport.self, purr_loopback_address(1), p.data, size);
    packet_steps(&p, 50);
    p.cookie = purr_client_status_of(p.client).cookie;
    PURR_CHECK(p.cookie && purr_client_status_of(p.client).state == PURR_SESSION_CONNECTED);
    return p;
}

static purr_writer packet_client(packet_peer *p, uint32_t ack, uint32_t offset, uint8_t count)
{
    purr_writer w = packet_begin(p, 5); // CLIENT
    purr_write_u16(&w, 1);
    purr_write_u16(&w, 0);
    const uint8_t code = count < 3u ? count : 3u;
    purr_write_u8(&w, (uint8_t)(code << 6)); // Compact flags: no ext, no chunk, no mask, no download
    purr_write_varint(&w, ack);
    purr_write_u8(&w, 0); // No SERVERs counted
    if (code == 3u) purr_write_u8(&w, count);
    if (count) purr_write_varint(&w, offset);
    return w;
}

static void packet_input(purr_writer *w, uint8_t value)
{
    purr_write_varint(w, 1);
    purr_write_u8(w, value);
}

PURR_TEST(session_packets_malformed_hello_cannot_replace_a_pending_connection)
{
    for (uint32_t kind = 0; kind < 2; kind++) {
        packet_peer p = packet_setup();
        const uint64_t cookie = purr_server_cookie(p.server, (purr_player_id){1});
        PURR_REQUIRE(cookie);
        purr_writer w = packet_hello(&p, 124u, kind ? 0x80u : 0);
        if (!kind) purr_write_u8(&w, 0);
        packet_send(&p, &w);
        PURR_CHECK(purr_server_cookie(p.server, (purr_player_id){1}) == cookie);
        w = packet_client(&p, 0, 0, 0);
        packet_send(&p, &w);
        PURR_CHECK(purr_server_connected(p.server, (purr_player_id){1}));
        packet_finish(&p);
    }
}

PURR_TEST(session_packets_validate_all_inputs_before_joining_or_applying)
{
    for (uint32_t kind = 0; kind < 6; kind++) {
        packet_peer p = packet_setup();
        purr_writer w = packet_client(&p, 0, 0, kind < 4 ? 2 : 0);
        if (kind < 4) packet_input(&w, 7);
        if (kind == 0) purr_write_varint(&w, 1); // Truncated second input
        if (kind == 1) packet_input(&w, 255); // Decoder rejects it
        if (kind == 2) purr_write_varint(&w, 0); // Empty second input
        if (kind == 3) { packet_input(&w, 8); purr_write_u8(&w, 0); } // Trailing bytes
        if (kind == 4) w = packet_client(&p, 1, 0, 0); // Acknowledges an unsent future tick
        if (kind == 5) w = packet_client(&p, 0, UINT32_MAX, 1); // Input tick would wrap
        packet_send(&p, &w);
        PURR_CHECK(!purr_server_connected(p.server, (purr_player_id){1}));
        w = packet_client(&p, 0, 0, 0); // A valid packet can still greet it
        packet_send(&p, &w);
        PURR_CHECK(purr_server_connected(p.server, (purr_player_id){1}));
        purr_server_update(p.server, 0.1);
        const packet_world *world = purr_server_world(p.server);
        PURR_CHECK(world->joins == 1);
        PURR_CHECK(world->input == 0); // First input of each rejected packet was not retained
        packet_finish(&p);
    }
}

PURR_TEST(session_packets_keep_valid_whole_and_delta_inputs)
{
    packet_peer p = packet_setup();
    purr_writer w = packet_client(&p, 0, 0, 2);
    packet_input(&w, 7);
    packet_input(&w, 11);
    packet_send(&p, &w);
    purr_server_update(p.server, 0.1);
    const packet_world *world = purr_server_world(p.server);
    PURR_CHECK(world->joins == 1 && world->ticks > 1);
    PURR_CHECK(world->input == 11);
    packet_finish(&p);
}

PURR_TEST(session_packets_far_future_inputs_cannot_suppress_late_input_feedback)
{
    packet_peer p = packet_setup();
    purr_writer w = packet_client(&p, 0, 100000, 1);
    packet_input(&w, 7); // Far outside the server's receive window
    packet_send(&p, &w);
    w = packet_client(&p, 0, 0, 1);
    packet_input(&w, 3);
    packet_send(&p, &w);
    purr_server_update(p.server, 0.1); // Tick zero arrived; all subsequent inputs are missing.
    purr_address from;
    uint32_t size;
    int32_t waited = INT32_MAX;
    while ((size = p.transport.receive(p.transport.self, &from, p.data, sizeof p.data)) > 0) {
        purr_reader r = {p.data, size, 0, false};
        (void)purr_read_u16(&r);
        if (purr_read_u8(&r) != (0x80u | 6u)) continue;
        (void)purr_read_u64(&r); // Session tag
        (void)purr_read_u16(&r); (void)purr_read_u16(&r);
        const uint8_t sflags = purr_read_u8(&r);
        if (sflags & 1u) (void)purr_read_varint(&r); // Held
        (void)purr_read_varint(&r); // Tick
        (void)purr_read_varint(&r); // Lead
        if (sflags & 4u) waited = purr_unzigzag(purr_read_varint(&r));
        PURR_CHECK(!r.failed);
    }
    PURR_CHECK(waited < 0); // The future claim cannot leave feedback stuck at tick zero's positive wait.
    PURR_CHECK(((const packet_world *)purr_server_world(p.server))->input == 3);
    packet_finish(&p);
}

static void packet_upload(packet_peer *p, uint32_t number, uint32_t sequence, uint32_t size, uint32_t index)
{
    purr_writer w = packet_begin(p, 10); // UPLOAD; CHUNK is 1000
    purr_write_varint(&w, number);
    purr_write_varint(&w, sequence);
    purr_write_varint(&w, size);
    purr_write_varint(&w, index);
    uint8_t bytes[1000];
    memset(bytes, 0xCC, sizeof bytes);
    const uint32_t n = size - index * 1000u < sizeof bytes ? size - index * 1000u : sizeof bytes;
    purr_write_u16(&w, (uint16_t)n);
    purr_write_bytes(&w, bytes, n);
    packet_send(p, &w);
}

// What the server's SERVERs say of the upload, or `before` where none came: one that would say nothing new waits a
// tick's time, and the test's clock stands still
static uint8_t packet_upload_state(packet_peer *p, const uint8_t before)
{
    uint8_t result = before;
    purr_address from;
    uint32_t size;
    while ((size = p->transport.receive(p->transport.self, &from, p->data, sizeof p->data)) > 0) {
        purr_reader r = {p->data, size, 0, false};
        (void)purr_read_u16(&r);
        if (purr_read_u8(&r) != (0x80u | 6u)) continue; // SERVER
        (void)purr_read_u64(&r);
        (void)purr_read_u16(&r); (void)purr_read_u16(&r);
        const uint8_t sflags = purr_read_u8(&r);
        if (sflags & 1u) (void)purr_read_varint(&r); // Held
        (void)purr_read_varint(&r); (void)purr_read_varint(&r); // Tick, lead
        if (sflags & 4u) (void)purr_read_varint(&r); // Wait
        result = (sflags & 2u) ? purr_read_u8(&r) : 0u;
        PURR_CHECK(!r.failed);
    }
    return result;
}

PURR_TEST(session_packets_upload_metadata_cannot_resize_or_resequence_existing_buffers)
{
    packet_peer p = packet_setup();
    purr_writer w = packet_client(&p, 0, 0, 0);
    packet_send(&p, &w);
    packet_upload(&p, 1, 1, 2000, 0);
    PURR_CHECK(packet_upload_state(&p, 0) == 1); // PART
    packet_upload(&p, 1, 1, PURR_COMMAND_LIMIT, 1024); // Index far outside original allocations
    PURR_CHECK(packet_upload_state(&p, 1) == 1);
    packet_upload(&p, 1, 1, 1025, 1); // A shorter final chunk cannot complete it either
    PURR_CHECK(packet_upload_state(&p, 1) == 1);
    packet_upload(&p, 1, 2, 2000, 1); // Same size, forged sequence
    PURR_CHECK(packet_upload_state(&p, 1) == 1);
    packet_upload(&p, 1, 1, 2000, 1);
    PURR_CHECK(packet_upload_state(&p, 0) == 2); // WHOLE, original transfer still usable
    packet_upload(&p, 2, 2, 2000, 0); // A new number legitimately starts a new transfer
    PURR_CHECK(packet_upload_state(&p, 0) == 1);
    packet_upload(&p, 2, 2, 2000, 1);
    PURR_CHECK(packet_upload_state(&p, 0) == 2);
    packet_finish(&p);
}

PURR_TEST(session_packets_cookie_proof_precedes_greeting_inputs_and_disconnect)
{
    packet_peer p = packet_setup();
    const uint64_t cookie = p.cookie;
    p.cookie ^= 1u;
    purr_writer w = packet_client(&p, 0, 0, 1);
    packet_input(&w, 7);
    packet_send(&p, &w);
    PURR_CHECK(!purr_server_connected(p.server, (purr_player_id){1}));
    p.cookie = cookie;
    p.nonce++;
    w = packet_client(&p, 0, 0, 0);
    packet_send(&p, &w);
    PURR_CHECK(!purr_server_connected(p.server, (purr_player_id){1}));
    p.nonce--;
    for (uint32_t cut = 4; cut < 16; cut++) {
        w = packet_client(&p, 0, 0, 0);
        w.size = cut;
        packet_send(&p, &w);
        PURR_CHECK(!purr_server_connected(p.server, (purr_player_id){1}));
    }
    w = packet_client(&p, 0, 0, 1);
    packet_input(&w, 3);
    packet_send(&p, &w);
    PURR_CHECK(purr_server_connected(p.server, (purr_player_id){1}));
    p.cookie ^= 1u;
    w = packet_client(&p, 0, 0, 1);
    packet_input(&w, 9);
    packet_send(&p, &w);
    w = packet_begin(&p, 7); // Forged BYE from the correct address
    packet_send(&p, &w);
    PURR_CHECK(purr_server_connected(p.server, (purr_player_id){1}));
    purr_server_update(p.server, 0.1);
    PURR_CHECK(((const packet_world *)purr_server_world(p.server))->input == 3);
    p.cookie = cookie;
    w = packet_begin(&p, 7);
    packet_send(&p, &w);
    PURR_CHECK(!purr_server_connected(p.server, (purr_player_id){1}));
    packet_finish(&p);
}

PURR_TEST(session_packets_hello_needs_existing_cookie_and_old_attempts_cannot_disconnect_reconnects)
{
    packet_peer p = packet_setup();
    purr_writer w = packet_client(&p, 0, 0, 0);
    packet_send(&p, &w);
    const uint64_t cookie = p.cookie;
    for (uint32_t mode = 0; mode < 2; mode++) {
        p.cookie = mode ? cookie ^ 1u : 0;
        w = packet_hello(&p, 124u, 0);
        packet_send(&p, &w);
        PURR_CHECK(purr_server_connected(p.server, (purr_player_id){1}));
        PURR_CHECK(purr_server_cookie(p.server, (purr_player_id){1}) == cookie);
    }
    p.cookie = cookie;
    w = packet_hello(&p, 124u, 0);
    packet_send(&p, &w); // Genuine reconnect with the same cookie
    w = packet_begin(&p, 7); // Cookie is right, attempt 123 is stale
    packet_send(&p, &w);
    PURR_CHECK(purr_server_connected(p.server, (purr_player_id){1}));
    p.nonce = 124u;
    w = packet_client(&p, 0, 0, 0);
    packet_send(&p, &w);
    PURR_CHECK(purr_server_connected(p.server, (purr_player_id){1}));
    w = packet_begin(&p, 7);
    packet_send(&p, &w);
    PURR_CHECK(!purr_server_connected(p.server, (purr_player_id){1}));
    packet_finish(&p);
}

PURR_TEST(session_packets_client_ignores_forged_server_frames_refusals_and_disconnects)
{
    packet_peer p = packet_connected_client();
    const uint64_t cookie = p.cookie;
    const uint32_t nonce = p.nonce;
    const uint32_t verified = purr_client_status_of(p.client).verified_tick;
    for (uint32_t mode = 0; mode < 2; mode++) {
        p.cookie = mode ? cookie : cookie ^ 1u;
        p.nonce = mode ? nonce ^ 1u : nonce;
        purr_writer w = packet_begin(&p, 6); // Valid SERVER syntax, forged credentials
        purr_write_u16(&w, 1); purr_write_u16(&w, 0);
        purr_write_u8(&w, 4u); // SERVER_HAS_WAITED, 0 pieces
        purr_write_varint(&w, 100000); // Forged server clock
        purr_write_varint(&w, 0); purr_write_varint(&w, purr_zigzag(-30001));
        p.server_transport.send(p.server_transport.self, purr_loopback_address(2), w.data, w.size);
        w = packet_begin(&p, 7);
        purr_write_u8(&w, 1); // ENDED
        p.server_transport.send(p.server_transport.self, purr_loopback_address(2), w.data, w.size);
        purr_client_update(p.client, p.now);
        PURR_CHECK(purr_client_status_of(p.client).state == PURR_SESSION_CONNECTED);
        PURR_CHECK(purr_client_status_of(p.client).server_tick < 100000);
    }
    p.cookie = cookie;
    p.nonce = nonce;
    purr_writer w = packet_begin(&p, 3); // REFUSE has only an echoed nonce, not the connected prefix.
    w.size = 4;
    purr_write_u32(&w, nonce);
    purr_write_u8(&w, 1);
    p.server_transport.send(p.server_transport.self, purr_loopback_address(2), w.data, w.size);
    w = packet_begin(&p, 7); // Even authenticated malformed BYE is ignored.
    p.server_transport.send(p.server_transport.self, purr_loopback_address(2), w.data, w.size);
    purr_client_update(p.client, p.now);
    PURR_CHECK(purr_client_status_of(p.client).state == PURR_SESSION_CONNECTED);
    packet_steps(&p, 10);
    PURR_CHECK(purr_client_status_of(p.client).verified_tick > verified);
    PURR_CHECK(purr_client_status_of(p.client).resyncs == 0 && purr_client_status_of(p.client).world_resends == 0);
    w = packet_begin(&p, 7);
    purr_write_u8(&w, 1);
    p.server_transport.send(p.server_transport.self, purr_loopback_address(2), w.data, w.size);
    purr_client_update(p.client, p.now);
    PURR_CHECK(purr_client_status_of(p.client).state == PURR_SESSION_OFFLINE);
    PURR_CHECK(purr_client_status_of(p.client).reason == PURR_DISCONNECT_ENDED);
    packet_finish(&p);
}

PURR_TEST(session_packets_forged_server_packets_cannot_keep_a_connection_alive)
{
    packet_peer p = packet_connected_client();
    p.cookie ^= 1u;
    for (uint32_t i = 0; i < 70; i++) {
        p.now += 0.1;
        purr_loopback_set_time(p.net, p.now);
        purr_writer w = packet_begin(&p, 7);
        purr_write_u8(&w, 0);
        p.server_transport.send(p.server_transport.self, purr_loopback_address(2), w.data, w.size);
        purr_client_update(p.client, p.now); // The genuine server has stopped updating.
    }
    PURR_CHECK(purr_client_status_of(p.client).state == PURR_SESSION_OFFLINE);
    PURR_CHECK(purr_client_status_of(p.client).reason == PURR_DISCONNECT_TIMED_OUT);
    packet_finish(&p);
}

// A machine that stood still (a browser's page locked while it compiles shaders, a debugger's break) hears nothing
// then, and its first update may come before its network hands over what arrived meanwhile: that time isn't the
// other side's silence, for a client or a server. What it doesn't hear once it runs again is
PURR_TEST(session_packets_time_a_machine_stood_still_is_not_the_others_silence)
{
    packet_peer p = packet_connected_client();
    const uint64_t received = purr_client_status_of(p.client).verified_tick;
    purr_server_update(p.server, p.now); // Nothing is on its way to either
    purr_client_update(p.client, p.now);
    p.now += 60.0;
    purr_loopback_set_time(p.net, p.now);
    purr_client_update(p.client, p.now);
    PURR_CHECK(purr_client_status_of(p.client).state == PURR_SESSION_CONNECTED);
    packet_steps(&p, 200);
    PURR_CHECK(purr_client_status_of(p.client).state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_client_status_of(p.client).verified_tick > received);
    packet_finish(&p);
}

PURR_TEST(session_packets_a_server_that_stood_still_keeps_its_players)
{
    packet_peer p = packet_connected_client();
    purr_server_update(p.server, p.now);
    p.now += 60.0;
    purr_loopback_set_time(p.net, p.now);
    purr_server_update(p.server, p.now); // Before anything of its player's is there
    PURR_CHECK(purr_server_connected(p.server, (purr_player_id){1}));
    packet_steps(&p, 600); // One it dropped would give up in here
    PURR_CHECK(purr_client_status_of(p.client).state == PURR_SESSION_CONNECTED);
    packet_finish(&p);
}

PURR_TEST(session_packets_a_host_gone_while_a_machine_stood_still_times_out_after_it)
{
    packet_peer p = packet_connected_client();
    p.now += 60.0;
    for (uint32_t i = 0; i < 70; i++) {
        purr_loopback_set_time(p.net, p.now);
        purr_client_update(p.client, p.now); // Its server never updates again
        if (i == 30) PURR_CHECK(purr_client_status_of(p.client).state == PURR_SESSION_CONNECTED);
        p.now += 0.1;
    }
    PURR_CHECK(purr_client_status_of(p.client).reason == PURR_DISCONNECT_TIMED_OUT);
    packet_finish(&p);
}

// The seconds a server keeps, or a client waits for, a machine that says nothing any more: until `most`, or 0 for past it
static double packet_silence(packet_peer *p, const bool servers, const double most)
{
    const double from = p->now;
    while (p->now - from < most) {
        p->now += 0.05;
        purr_loopback_set_time(p->net, p->now);
        if (servers) purr_server_update(p->server, p->now);
        else purr_client_update(p->client, p->now);
        const bool there = servers ? purr_server_connected(p->server, (purr_player_id){1})
                                   : purr_client_status_of(p->client).state == PURR_SESSION_CONNECTED;
        if (!there) return p->now - from;
    }
    return 0.0;
}

static packet_peer packet_connected_with(const purr_game *game, const uint32_t timeout, const bool says_lost)
{
    packet_peer p = {.net = purr_loopback_create(1234)};
    p.server_transport = purr_loopback_endpoint(p.net, 1);
    p.transport = purr_loopback_endpoint(p.net, 2);
    p.server_transport.says_lost = p.transport.says_lost = says_lost;
    p.server = purr_server_create(&(purr_server_desc){.game = game, .timeout = timeout, .wait_for_first = true,
        .transports = {p.server_transport}}, 0);
    p.client = purr_client_create(&(purr_client_desc){.game = game, .timeout = timeout, .transport = p.transport,
        .server = purr_loopback_address(1)}, 0);
    packet_steps(&p, 50);
    PURR_CHECK(purr_client_status_of(p.client).state == PURR_SESSION_CONNECTED);
    return p;
}

PURR_TEST(session_packets_a_silent_machine_is_given_up_on_after_the_timeout)
{
    purr_game says = packet_game;
    says.timeout = 12u;
    // Its game's, 5 seconds without one, and what the program says over the game's
    const struct { const purr_game *game; uint32_t said; double expect; } cases[] = {
        {&packet_game, 0u, 5.0}, {&says, 0u, 12.0}, {&says, 3u, 3.0},
    };
    for (uint32_t i = 0; i < 3u; i++) {
        for (uint32_t servers = 0; servers < 2u; servers++) {
            packet_peer p = packet_connected_with(cases[i].game, cases[i].said, false);
            const double waited = packet_silence(&p, servers, 60.0);
            PURR_CHECK(waited > cases[i].expect - 0.1 && waited < cases[i].expect + 0.2);
            packet_finish(&p);
        }
    }
}

PURR_TEST(session_packets_a_network_that_says_who_it_lost_drops_nobody_for_silence)
{
    packet_peer p = packet_connected_with(&packet_game, 0u, true);
    PURR_CHECK(packet_silence(&p, true, 120.0) == 0.0);
    // Two minutes behind, it's in the match still, and gets all of it again
    packet_steps(&p, 600);
    const purr_client_status status = purr_client_status_of(p.client);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_server_tick(p.server) - status.verified_tick < 30u);
    PURR_CHECK(packet_silence(&p, false, 120.0) == 0.0);
    packet_steps(&p, 600);
    PURR_CHECK(purr_client_status_of(p.client).state == PURR_SESSION_CONNECTED);
    // What the network says ends it at once
    PURR_CHECK(purr_server_lost(p.server, 0u, purr_loopback_address(2)));
    PURR_CHECK(!purr_server_connected(p.server, (purr_player_id){1}));
    packet_finish(&p);
}

// Its connection lives, so the server would wait for the network's word for good
PURR_TEST(session_packets_a_joiner_nobody_answers_gives_up_where_the_network_lives)
{
    packet_peer p = {.net = purr_loopback_create(1234)};
    p.transport = purr_loopback_endpoint(p.net, 2);
    p.transport.says_lost = true;
    p.client = purr_client_create(&(purr_client_desc){.game = &packet_game, .transport = p.transport,
        .server = purr_loopback_address(1)}, 0);
    for (; p.now < 8.0; p.now += 0.05) purr_client_update(p.client, p.now);
    PURR_CHECK(purr_client_status_of(p.client).reason == PURR_DISCONNECT_TIMED_OUT);
    purr_client_destroy(p.client);
    purr_loopback_destroy(p.net);
}

static uint64_t packet_failed_entropy(void) { return 0; }

PURR_TEST(session_packets_reconnect_can_verify_a_kick_before_receiving_a_welcome)
{
    packet_peer p = packet_connected_client();
    PURR_REQUIRE(purr_server_kick(p.server, (purr_player_id){1}, "Bye"));
    purr_client_destroy(p.client); // Its transport closes before it hears the kick.
    p.transport = purr_loopback_endpoint(p.net, 2);
    p.client = purr_client_create(&(purr_client_desc){.game = &packet_game, .transport = p.transport,
        .server = purr_loopback_address(1), .cookie = p.cookie}, p.now);
    packet_steps(&p, 10);
    const purr_client_status status = purr_client_status_of(p.client);
    PURR_CHECK(status.state == PURR_SESSION_OFFLINE && status.reason == PURR_DISCONNECT_KICKED);
    PURR_CHECK(strcmp(status.message, "Bye") == 0);
    packet_finish(&p);
}

PURR_TEST(session_packets_failed_entropy_does_not_issue_known_cookie_credentials)
{
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &packet_game,
        .entropy = packet_failed_entropy}, 0);
    PURR_CHECK(server == NULL);
    if (server) purr_server_destroy(server);
}

// Ticks to a player: each in a few datagrams in a row, as many as the loss
// the player's CLIENTs measure takes; then only once a CLIENT shows it lost,
// or nothing was heard of it for as long as an acknowledgement takes
// (session.c, send_frames). A raw peer says what it likes of the ticks and the
// datagrams it has, and counts the times each tick comes.
#define FRAMES_COUNTED 16384u

typedef struct frames_seen {
    uint16_t counts[FRAMES_COUNTED]; // Times each tick came
    uint32_t base;       // The first tick the tests speak of
    uint32_t tick;       // The server's, as its last datagram said
    uint16_t said;       // ...and its time
    uint32_t datagrams;  // SERVERs the last read took...
    uint32_t pieces;     // ...and the ticks in them
    uint32_t got;        // SERVERs read so far
    uint32_t lose_every; // Of those, each one in this many it says it didn't read; 0: it says them all
    uint32_t late_every; // ...and each one in this many it counts a CLIENT late, as one that came out of order
    uint32_t late;       // Read, and not counted yet
    uint8_t claimed;     // ...so this many, wrapping, is what it says
    uint16_t their_time;
} frames_seen;

static void frames_read(packet_peer *p, frames_seen *seen)
{
    purr_address from;
    uint32_t size;
    seen->datagrams = 0;
    seen->pieces = 0;
    while ((size = p->transport.receive(p->transport.self, &from, p->data, sizeof p->data)) > 0) {
        purr_reader r = {p->data, size, 0, false};
        (void)purr_read_u16(&r);
        if (purr_read_u8(&r) != (0x80u | 6u)) continue; // SERVER
        (void)purr_read_u64(&r);
        seen->said = purr_read_u16(&r);
        (void)purr_read_u16(&r);
        const uint8_t sflags = purr_read_u8(&r);
        if (sflags & 1u) (void)purr_read_varint(&r); // Held
        seen->tick = purr_read_varint(&r);
        (void)purr_read_varint(&r); // Lead
        if (sflags & 4u) (void)purr_read_varint(&r); // Wait
        PURR_CHECK((sflags & 2u) == 0); // No upload
        const uint8_t pcode = (uint8_t)((sflags >> 3) & 3u);
        const uint8_t pieces = pcode == 3u ? purr_read_u8(&r) : pcode;
        for (uint32_t i = 0; i < pieces; i++) {
            const uint32_t back = purr_read_varint(&r) >> 1u; // (Its lowest bit: without what came early)
            const uint32_t total = purr_read_varint(&r);
            PURR_REQUIRE(!r.failed && back > 0 && back <= seen->tick && total > 0 && total <= 1000u);
            PURR_REQUIRE(purr_read_bytes(&r, total) != NULL);
            if (seen->tick - back < FRAMES_COUNTED) seen->counts[seen->tick - back]++;
            seen->pieces++;
        }
        PURR_CHECK(!r.failed && r.at == r.size);
        seen->datagrams++;
        seen->got++;
        if (seen->late_every && seen->got % seen->late_every == 0) {
            seen->late++;
        } else if (!seen->lose_every || seen->got % seen->lose_every) {
            seen->claimed = (uint8_t)(seen->claimed + 1u + seen->late);
            seen->late = 0;
        }
    }
}

// A CLIENT that has every tick before `ack` and those of `mask` from it on,
// echoes `echo` and has read as many SERVERs as it claims. Queued: the server
// reads it at its next update.
static void frames_say(packet_peer *p, frames_seen *seen, uint16_t echo, uint32_t ack, uint64_t mask)
{
    purr_writer w = packet_begin(p, 5); // CLIENT
    purr_write_u16(&w, ++seen->their_time);
    purr_write_u16(&w, echo);
    purr_write_u8(&w, mask ? 4u : 0u); // CLIENT_PKT_MASK when mask != 0; 0 inputs
    purr_write_varint(&w, ack);
    if (mask) purr_write_varint64(&w, mask);
    purr_write_u8(&w, seen->claimed);
    PURR_CHECK(!w.overflow);
    p->transport.send(p->transport.self, purr_loopback_address(1), w.data, w.size);
}

static void frames_update(packet_peer *p, frames_seen *seen, uint32_t updates)
{
    for (uint32_t i = 0; i < updates; i++) {
        p->now += 1.0 / 60.0;
        purr_server_update(p->server, p->now);
        frames_read(p, seen);
    }
}

// Says the same with an old echo after it, so the server's round trip stays a second whatever was just echoed:
// nothing goes again for want of an acknowledgement for a second and a half
static void frames_slow(packet_peer *p, frames_seen *seen, uint32_t ack, uint64_t mask)
{
    frames_say(p, seen, (uint16_t)(seen->said - 1000u), ack, mask);
}

// Updates in which the peer reads every datagram at once and has every tick
static void frames_keep_up(packet_peer *p, frames_seen *seen, uint32_t updates)
{
    for (uint32_t i = 0; i < updates; i++) {
        frames_say(p, seen, seen->said, seen->tick, 0);
        frames_update(p, seen, 1);
        PURR_CHECK(seen->datagrams == 1);
    }
}

// In the match, with the datagrams the loss is measured over once all read, so ticks go in two datagrams; then
// silent, with every tick before `base` acknowledged
static packet_peer frames_setup(frames_seen *seen)
{
    packet_peer p = packet_setup();
    memset(seen, 0, sizeof *seen);
    p.now = 1.0;
    frames_say(&p, seen, 0, 0, 0);
    frames_update(&p, seen, 1);
    PURR_CHECK(purr_server_connected(p.server, (purr_player_id){1}));
    frames_keep_up(&p, seen, 520);
    seen->base = seen->tick;
    frames_slow(&p, seen, seen->base, 0);
    return p;
}

PURR_TEST(session_frames_go_in_two_datagrams_then_wait_for_word_of_them)
{
    frames_seen *seen = malloc(sizeof *seen);
    packet_peer p = frames_setup(seen);
    for (uint32_t i = 0; i < 60; i++) {
        frames_update(&p, seen, 1);
        PURR_CHECK(seen->datagrams == 1); // One an update, whatever it lacks
    }
    const uint32_t base = seen->base;
    PURR_REQUIRE(seen->tick > base + 50u);
    for (uint32_t t = base; t + 2 < seen->tick; t++) PURR_CHECK(seen->counts[t] == 2);
    // Nothing heard of the first for as long as an acknowledgement takes: once more, then quiet again
    frames_update(&p, seen, 24);
    PURR_CHECK(seen->counts[base] == 2 && seen->counts[base + 1u] == 2);
    frames_update(&p, seen, 30);
    PURR_CHECK(seen->counts[base] == 3 && seen->counts[base + 1u] == 3);
    for (uint32_t t = base + 40u; t < base + 50u; t++) PURR_CHECK(seen->counts[t] == 2);
    packet_finish(&p);
    free(seen);
}

PURR_TEST(session_frames_go_in_eight_datagrams_until_the_loss_is_measured)
{
    frames_seen *seen = malloc(sizeof *seen);
    packet_peer p = packet_setup();
    memset(seen, 0, sizeof *seen);
    p.now = 1.0;
    frames_say(&p, seen, 0, 0, 0);
    frames_update(&p, seen, 1);
    frames_say(&p, seen, (uint16_t)(seen->said - 1000u), 0, 0);
    frames_update(&p, seen, 40);
    for (uint32_t t = 0; t < seen->tick; t++) {
        if (seen->counts[t]) { seen->base = t; break; }
    }
    for (uint32_t t = seen->base; t + 9 < seen->tick; t++) PURR_CHECK(seen->counts[t] == 8);
    packet_finish(&p);
    free(seen);
}

PURR_TEST(session_frames_shown_lost_go_again_at_once_and_once)
{
    frames_seen *seen = malloc(sizeof *seen);
    packet_peer p = frames_setup(seen);
    frames_update(&p, seen, 20);
    const uint32_t base = seen->base;
    // It read a datagram of the last update and hasn't a tick that went in that update: nothing says that one
    // was lost (an update can send several datagrams, which come one by one)
    const uint32_t last = seen->tick - 2u; // The one whose second datagram the last update's was
    PURR_REQUIRE(last > base + 8u && last - base < 60u && seen->counts[last] == 2);
    const uint64_t but_last = ((1ull << (seen->tick - base)) - 1ull) & ~(1ull << (last - base));
    frames_say(&p, seen, seen->said, base, but_last);
    frames_slow(&p, seen, base, but_last);
    frames_update(&p, seen, 1);
    PURR_CHECK(seen->counts[last] == 2);
    const uint32_t made = seen->tick - base;
    PURR_REQUIRE(made >= 12 && made < 60);
    // It read the last datagram and has every tick so far but the first and the sixth
    const uint64_t all = (1ull << made) - 1ull;
    const uint64_t lacks = all & ~(1ull << 0) & ~(1ull << 5);
    const uint16_t heard = seen->said;
    frames_say(&p, seen, heard, base, lacks);
    frames_slow(&p, seen, base, lacks);
    frames_update(&p, seen, 1);
    PURR_CHECK(seen->counts[base] == 3 && seen->counts[base + 5u] == 3); // At once, with no wait for a time
    PURR_CHECK(seen->counts[base + 1u] == 2 && seen->counts[base + 4u] == 2 && seen->counts[base + 6u] == 2);
    PURR_CHECK(seen->datagrams == 1);
    // The same word again says nothing new: it's of before they went again
    frames_say(&p, seen, heard, base, lacks);
    frames_slow(&p, seen, base, lacks);
    frames_update(&p, seen, 10);
    PURR_CHECK(seen->counts[base] == 3 && seen->counts[base + 5u] == 3);
    // Ticks were lost in both their datagrams, at once: the ticks after go in three
    for (uint32_t t = base + made + 2u; t + 5 < seen->tick; t++) PURR_CHECK(seen->counts[t] == 3);
    // Word from after they went again, still without the sixth: once more. The first it now has, and hasn't run
    const uint32_t later = seen->tick;
    PURR_REQUIRE(later - base < 60);
    const uint64_t but_sixth = ((1ull << (later - base)) - 1ull) & ~(1ull << 5);
    frames_say(&p, seen, seen->said, base, but_sixth);
    frames_slow(&p, seen, base, but_sixth);
    frames_update(&p, seen, 1);
    PURR_CHECK(seen->counts[base] == 3 && seen->counts[base + 5u] == 4);
    // ...and a tick shown lost twice counts once: still three
    frames_update(&p, seen, 12);
    for (uint32_t t = later + 2u; t + 5 < seen->tick; t++) PURR_CHECK(seen->counts[t] == 3);
    PURR_CHECK(seen->counts[base] == 3 && seen->counts[base + 5u] == 4 && seen->counts[base + 1u] == 2);
    // A CLIENT from before those, come late, says what it had then: nothing goes for it
    seen->their_time -= 20u;
    frames_say(&p, seen, heard, base, 0);
    seen->their_time += 20u;
    const uint16_t second = seen->counts[base + 1u], third = seen->counts[base + 2u];
    frames_update(&p, seen, 3);
    PURR_CHECK(seen->counts[base + 1u] == second && seen->counts[base + 2u] == third && seen->counts[base] == 3);
    packet_finish(&p);
    free(seen);
}

// How many datagrams in a row a new tick goes in now: the peer says nothing of the ticks from here for a while
static uint32_t frames_copies(packet_peer *p, frames_seen *seen)
{
    const uint32_t from = seen->tick;
    frames_slow(p, seen, from, 0);
    frames_update(p, seen, 14);
    const uint32_t copies = seen->counts[from + 1u];
    for (uint32_t t = from + 1u; t + 9u < seen->tick; t++) PURR_CHECK(seen->counts[t] == copies);
    return copies;
}

PURR_TEST(session_frames_copies_follow_the_loss_measured)
{
    frames_seen *seen = malloc(sizeof *seen);
    packet_peer p = frames_setup(seen);
    PURR_CHECK(frames_copies(&p, seen) == 2);
    // One datagram in a hundred lost, for as many as the loss is measured over and a few: three in a row keep a
    // tick from being lost in all of them more than once in a hundred thousand (0.01 cubed)
    seen->lose_every = 100;
    frames_keep_up(&p, seen, 600);
    PURR_CHECK(frames_copies(&p, seen) == 3);
    // One in eight: six
    seen->lose_every = 8;
    frames_keep_up(&p, seen, 600);
    PURR_CHECK(frames_copies(&p, seen) == 6);
    // None: two again, once that many were all read
    seen->lose_every = 0;
    frames_keep_up(&p, seen, 1100);
    PURR_CHECK(frames_copies(&p, seen) == 2);
    // One in five comes out of order, counted a CLIENT late: none is lost
    seen->late_every = 5;
    frames_keep_up(&p, seen, 1100);
    PURR_CHECK(frames_copies(&p, seen) == 2);
    seen->late_every = 0;
    // A network gone bad shows within a second, not at the next measure: with one in four lost, sixteen were
    // by then, eight or more of them among the last counted apart, which four datagrams are for
    seen->lose_every = 4;
    frames_keep_up(&p, seen, 64);
    PURR_CHECK(frames_copies(&p, seen) >= 4);
    // Every datagram lost: eight, never more
    seen->lose_every = 1;
    frames_keep_up(&p, seen, 600);
    PURR_CHECK(frames_copies(&p, seen) == 8);
    seen->lose_every = 0;
    frames_keep_up(&p, seen, 1100);
    PURR_CHECK(frames_copies(&p, seen) == 2);
    PURR_CHECK(purr_server_connected(p.server, (purr_player_id){1}));
    packet_finish(&p);
    free(seen);
}

PURR_TEST(session_frames_hostile_acknowledgements_cost_a_bounded_number_of_datagrams)
{
    frames_seen *seen = malloc(sizeof *seen);
    packet_peer p = frames_setup(seen);
    frames_update(&p, seen, 10);
    // An echo of a time the server never said shows nothing lost
    const uint32_t base = seen->base;
    const uint32_t before = seen->tick;
    frames_say(&p, seen, (uint16_t)(seen->said + 500u), base, 0);
    frames_slow(&p, seen, base, 0);
    frames_update(&p, seen, 12);
    for (uint32_t t = base; t + 2 < before; t++) PURR_CHECK(seen->counts[t] == 2);
    // A tick that isn't made yet, and bits for ticks that aren't: refused, or the peer's own loss
    frames_say(&p, seen, seen->said, seen->tick + 1000u, UINT64_MAX);
    frames_say(&p, seen, seen->said, UINT32_MAX, UINT64_MAX);
    frames_update(&p, seen, 2);
    PURR_CHECK(purr_server_connected(p.server, (purr_player_id){1}));
    // Every update it says it read the last datagram and has nothing, then something else, with whatever count
    // of datagrams read: each tick it lacks comes once an update at most, in no more datagrams than an update
    // may send
    uint32_t most = 0;
    for (uint32_t i = 0; i < 120; i++) {
        seen->claimed = (uint8_t)(i * 97u);
        frames_say(&p, seen, seen->said, base, 0);
        seen->claimed = (uint8_t)(i * 31u + 200u);
        frames_say(&p, seen, (uint16_t)(seen->said - (uint16_t)(i * 7919u)), base, i % 3u ? 0 : UINT64_MAX << (i % 64u));
        const uint16_t had = seen->counts[base + 3u];
        frames_update(&p, seen, 1);
        if (seen->datagrams > most) most = seen->datagrams;
        PURR_CHECK(seen->counts[base + 3u] <= had + 1u);
    }
    PURR_CHECK(most >= 1 && most <= 8);
    // Then that it never has the last twenty ticks, and never read a datagram, though it echoes each: ticks go
    // in eight datagrams, never more
    for (uint32_t i = 0; i < 80; i++) {
        seen->claimed = 7;
        frames_say(&p, seen, seen->said, seen->tick - 20u, 0);
        frames_update(&p, seen, 1);
        PURR_CHECK(seen->datagrams >= 1 && seen->datagrams <= 8);
    }
    PURR_CHECK(frames_copies(&p, seen) == 8);
    PURR_CHECK(purr_server_connected(p.server, (purr_player_id){1}));
    packet_finish(&p);
    free(seen);
}

PURR_TEST(session_frames_further_copies_take_a_quarter_of_a_datagram_at_most)
{
    frames_seen *seen = malloc(sizeof *seen);
    packet_peer p = frames_setup(seen);
    const uint32_t base = seen->base;
    // Two and a half seconds with no word of 150 ticks, from a peer three seconds away: each went twice
    frames_say(&p, seen, (uint16_t)(seen->said - 3000u), base, 0);
    frames_update(&p, seen, 150);
    const uint32_t made = seen->tick;
    PURR_REQUIRE(made >= base + 140u);
    for (uint32_t t = base; t + 2 < made; t++) PURR_CHECK(seen->counts[t] == 2);
    // The first was lost in both its datagrams, so ticks go in three: some ninety that the peer said nothing
    // of went in two. The newest sixty-four of them get one more, the newest first, a quarter of a datagram at a
    // time, in the one datagram an update sends; the ones before those are too old for a datagram's loss to
    // be what keeps them from the peer
    const uint64_t but_first = UINT64_MAX & ~1ull;
    frames_say(&p, seen, seen->said, base, but_first);
    frames_say(&p, seen, (uint16_t)(seen->said - 3000u), base, but_first);
    frames_update(&p, seen, 1);
    PURR_CHECK(seen->counts[base] == 3);
    PURR_CHECK(seen->datagrams == 1);
    frames_update(&p, seen, 1);
    PURR_CHECK(seen->datagrams == 1);
    PURR_CHECK(seen->pieces >= 25 && seen->pieces <= 44); // Seven bytes each: where it is, its size, half its hash and its parts
    PURR_CHECK(seen->counts[made - 3u] == 3 && seen->counts[made - 12u] == 3); // The newest first
    PURR_CHECK(seen->counts[made - 50u] == 2);
    for (uint32_t i = 0; i < 6; i++) {
        frames_update(&p, seen, 1);
        PURR_CHECK(seen->datagrams == 1 && seen->pieces <= 44);
    }
    for (uint32_t t = made - 55u; t + 2 < made; t++) PURR_CHECK(seen->counts[t] == 3);
    for (uint32_t t = base + 64u; t + 75u < made; t++) PURR_CHECK(seen->counts[t] == 2); // Too old
    for (uint32_t t = base + 1u; t < base + 64u; t++) PURR_CHECK(seen->counts[t] == 2); // It said it has those
    packet_finish(&p);
    free(seen);
}

// A real client 50 ms from its server, whose datagrams to it a test can lose
typedef struct frames_lossy {
    purr_transport inner;
    uint32_t lose; // SERVERs to drop from here
    uint8_t last[PURR_NET_MTU]; // The last SERVER that went, to read its ticks
    uint32_t last_size;
} frames_lossy;

static void frames_lossy_send(void *self, purr_address to, const void *data, uint32_t size)
{
    frames_lossy *l = self;
    if (size > 2 && size <= sizeof l->last && ((const uint8_t *)data)[2] == (0x80u | 6u)) {
        if (l->lose) {
            l->lose--;
            return;
        }
        memcpy(l->last, data, size);
        l->last_size = size;
    }
    l->inner.send(l->inner.self, to, data, size);
}

static uint32_t frames_lossy_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    frames_lossy *l = self;
    return l->inner.receive(l->inner.self, from, data, capacity);
}

// Ticks in the last SERVER that went
static uint32_t frames_lossy_pieces(const frames_lossy *l)
{
    purr_reader r = {l->last, l->last_size, 11u, false};
    (void)purr_read_u16(&r); (void)purr_read_u16(&r);
    const uint8_t sflags = purr_read_u8(&r);
    if (sflags & 1u) (void)purr_read_varint(&r); // Held
    (void)purr_read_varint(&r); (void)purr_read_varint(&r); // Tick, lead
    if (sflags & 4u) (void)purr_read_varint(&r); // Wait
    if (sflags & 2u) {
        const uint8_t up = purr_read_u8(&r);
        if (up == 1u) { (void)purr_read_varint(&r); (void)purr_read_varint(&r); (void)purr_read_u64(&r); }
        else if (up == 2u) { (void)purr_read_varint(&r); (void)purr_read_varint(&r); }
    }
    const uint8_t pcode = (uint8_t)((sflags >> 3) & 3u);
    return pcode == 3u ? purr_read_u8(&r) : pcode;
}

typedef struct frames_match {
    frames_lossy lossy;
    purr_loopback *net;
    purr_server *server;
    purr_client *client;
    double now;
} frames_match;

// How far behind the server's the client's verified world got, in ticks, over `updates`
static uint32_t frames_run(frames_match *m, uint32_t updates)
{
    uint32_t most = 0;
    for (uint32_t i = 0; i < updates; i++) {
        m->now += 1.0 / 60.0;
        purr_loopback_set_time(m->net, m->now);
        purr_client_update(m->client, m->now);
        purr_server_update(m->server, m->now);
        const uint32_t verified = purr_client_status_of(m->client).verified_tick;
        const uint32_t tick = purr_server_tick(m->server);
        if (tick > verified && tick - verified > most) most = tick - verified;
    }
    return most;
}

PURR_TEST(session_frames_a_lost_datagram_stalls_nobody_and_two_cost_a_round_trip)
{
    frames_match *m = calloc(1, sizeof *m);
    m->net = purr_loopback_create(77);
    purr_loopback_set_conditions(m->net, (purr_net_conditions){.latency = 0.05});
    m->lossy.inner = purr_loopback_endpoint(m->net, 1);
    m->server = purr_server_create(&(purr_server_desc){.game = &packet_game, .wait_for_first = true,
        .transports = {{.self = &m->lossy, .send = frames_lossy_send, .receive = frames_lossy_receive}}}, 0);
    m->client = purr_client_create(&(purr_client_desc){.game = &packet_game,
        .transport = purr_loopback_endpoint(m->net, 2), .server = purr_loopback_address(1), .lead = 2}, 0);
    PURR_REQUIRE(m->server && m->client);
    frames_run(m, 60);
    PURR_REQUIRE(purr_client_status_of(m->client).state == PURR_SESSION_CONNECTED);
    PURR_CHECK(frames_lossy_pieces(&m->lossy) >= 5); // Every tick it hasn't acknowledged, until its datagrams are counted
    frames_run(m, 600);
    const uint32_t steady = frames_run(m, 120); // With nothing lost
    PURR_CHECK(steady >= 3 && steady <= 8);
    PURR_CHECK(frames_lossy_pieces(&m->lossy) == 2); // The tick just made and the one before

    // One datagram lost: the tick it had is in the next one too. One alone says nothing of how many are lost, so
    // ticks still go in two
    m->lossy.lose = 1;
    PURR_CHECK(frames_run(m, 40) <= steady + 1u);
    PURR_CHECK(frames_lossy_pieces(&m->lossy) == 2);
    frames_run(m, 1100);
    PURR_CHECK(frames_lossy_pieces(&m->lossy) == 2);
    // Two lost, some datagrams apart: each tick was in another. Two of so few is a loss three datagrams are for,
    // until as many are counted with none lost
    m->lossy.lose = 1;
    PURR_CHECK(frames_run(m, 20) <= steady + 1u);
    m->lossy.lose = 1;
    PURR_CHECK(frames_run(m, 40) <= steady + 1u);
    PURR_CHECK(frames_lossy_pieces(&m->lossy) == 3);
    frames_run(m, 1100);
    PURR_CHECK(frames_lossy_pieces(&m->lossy) == 2);

    // Two in a row: a tick was in neither of its datagrams. It comes when the client's word of the datagram
    // after them gets back, a round trip, not when the server gives up waiting for an acknowledgement (half as
    // long again), and the ticks after go in more datagrams
    m->lossy.lose = 2;
    const uint32_t stalled = frames_run(m, 40);
    PURR_CHECK(stalled > steady + 1u);
    PURR_CHECK(stalled <= steady + 9u);
    PURR_CHECK(frames_lossy_pieces(&m->lossy) >= 3 && frames_lossy_pieces(&m->lossy) <= 5);
    PURR_CHECK(frames_run(m, 40) <= steady);
    // ...so two in a row lost again stall nobody
    m->lossy.lose = 2;
    PURR_CHECK(frames_run(m, 40) <= steady + 2u);
    PURR_CHECK(purr_client_status_of(m->client).resyncs == 0 && purr_client_status_of(m->client).world_resends == 0);
    purr_client_destroy(m->client);
    purr_server_destroy(m->server);
    purr_loopback_destroy(m->net);
    free(m);
}

// A client's inputs: the newest, as far back as one could still be in time for its tick by the server's word
// of how long they wait (session.c, send_client). Its CLIENTs are read as they go.
typedef struct inputs_seen {
    purr_transport inner;
    uint32_t most;  // The most inputs a CLIENT carried since this was cleared...
    uint32_t last;  // ...and the last one's
    uint32_t count; // CLIENTs that went
} inputs_seen;

static void inputs_seen_send(void *self, purr_address to, const void *data, uint32_t size)
{
    inputs_seen *seen = self;
    purr_reader r = {data, size, 2u, false};
    if (size > 2 && purr_read_u8(&r) == (0x80u | 5u)) { // CLIENT
        (void)purr_read_u64(&r);
        (void)purr_read_u16(&r); (void)purr_read_u16(&r);
        const uint8_t cflags = purr_read_u8(&r);
        if ((cflags & 1u) == 0) { // Neither a world nor a repair asked for (no CLIENT_PKT_EXT)
            if (cflags & 2u) {
                const uint32_t chunks = purr_read_varint(&r);
                const uint32_t have = chunks ? purr_read_varint(&r) : 0u;
                if (chunks && have) {
                    const uint8_t words = purr_read_u8(&r);
                    for (uint8_t i = 0; i < words; i++) (void)purr_read_u64(&r);
                }
            }
            if ((cflags & 16u) == 0) (void)purr_read_varint(&r); // verified
            if (cflags & 4u) (void)purr_read_varint64(&r);       // frame_mask
            (void)purr_read_u8(&r);                              // SERVERs read
            if (cflags & 8u) {
                const uint32_t dl = purr_read_varint(&r);
                const uint32_t has = dl ? purr_read_varint(&r) : 0u;
                if (dl && has) (void)purr_read_u64(&r);
            }
            const uint8_t code = (uint8_t)((cflags >> 6) & 3u);
            const bool delta = (cflags & 32u) != 0;
            const uint8_t inputs = code == 3u ? purr_read_u8(&r) : (code == 0u && delta) ? 3u : code;
            if (inputs) (void)purr_read_varint(&r); // first - verified
            if (!r.failed) {
                seen->last = inputs;
                if (inputs > seen->most) seen->most = inputs;
                seen->count++;
            }
        }
    }
    seen->inner.send(seen->inner.self, to, data, size);
}

static uint32_t inputs_seen_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    inputs_seen *seen = self;
    return seen->inner.receive(seen->inner.self, from, data, capacity);
}

static void inputs_sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    *(uint8_t *)input = (uint8_t)(tick % 200u); // Another every tick, as a hand on a mouse
}

PURR_TEST(session_inputs_go_only_while_they_can_be_in_time)
{
    frames_match *m = calloc(1, sizeof *m);
    inputs_seen *seen = calloc(1, sizeof *seen);
    m->net = purr_loopback_create(78);
    purr_loopback_set_conditions(m->net, (purr_net_conditions){.latency = 0.05});
    m->lossy.inner = purr_loopback_endpoint(m->net, 1);
    seen->inner = purr_loopback_endpoint(m->net, 2);
    m->server = purr_server_create(&(purr_server_desc){.game = &packet_game, .wait_for_first = true,
        .transports = {{.self = &m->lossy, .send = frames_lossy_send, .receive = frames_lossy_receive}}}, 0);
    m->client = purr_client_create(&(purr_client_desc){.game = &packet_game, .sample = inputs_sample,
        .transport = {.self = seen, .send = inputs_seen_send, .receive = inputs_seen_receive},
        .server = purr_loopback_address(1), .lead = 2}, 0);
    PURR_REQUIRE(m->server && m->client);
    frames_run(m, 240);
    PURR_REQUIRE(purr_client_status_of(m->client).state == PURR_SESSION_CONNECTED);
    // Six ticks' round trip, and inputs two ticks early: nine or ten inputs were unacknowledged at any time,
    // and each CLIENT had them all. At 0% loss it has the newest four: two ticks' wait, the next, and one to spare
    seen->most = seen->count = 0;
    frames_run(m, 120);
    PURR_CHECK(seen->count >= 100);
    const uint32_t waits = (uint32_t)(purr_client_status_of(m->client).early_ms * 0.06f + 0.5f); // Ticks its inputs wait
    PURR_CHECK(waits >= 1 && waits <= 4);
    PURR_CHECK(seen->most >= waits + 2u && seen->most <= waits + 3u); // Those, the one being sampled, and one quiet spare
    const uint32_t steady = seen->most;
    const uint32_t late = purr_client_status_of(m->client).late_ticks;
    // The server's word stops coming for half a second (every SERVER lost): no more inputs for it, where each
    // CLIENT used to grow by one. And none of the thirty ticks' inputs was late for that
    m->lossy.lose = 30;
    seen->most = 0;
    frames_run(m, 30);
    PURR_CHECK(seen->most <= steady + 1u);
    frames_run(m, 120);
    PURR_CHECK(m->lossy.lose == 0);
    PURR_CHECK(purr_client_status_of(m->client).late_ticks == late);
    PURR_CHECK(((const packet_world *)purr_server_world(m->server))->input == (uint8_t)((purr_server_tick(m->server) - 1u) % 200u));
    PURR_CHECK(purr_client_status_of(m->client).resyncs == 0 && purr_client_status_of(m->client).world_resends == 0);
    purr_client_destroy(m->client);
    purr_server_destroy(m->server);
    purr_loopback_destroy(m->net);
    free(seen);
    free(m);
}

static void held_sample(void *user, uint32_t tick, void *input)
{
    (void)tick;
    *(uint8_t *)input = *(const uint8_t *)user;
}

// After the clock has settled, slow just one direction by two ticks during a hold.
// Only ACKs go at first. The next press should still last all five ticks.
PURR_TEST(session_changes_only_learns_of_a_slower_upload_from_idle_acks)
{
    // At 26 ticks the press also carries two older samples to fill the datagram's
    // input run. Counting either as late moves the clock and stretches the press.
    const struct { bool upload; uint32_t delay; } cases[] = {{false, 30}, {true, 30}, {true, 26}};
    for (uint32_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        const bool upload = cases[i].upload;
        const double start = 49.2; // The millisecond stamps wrap during the hold
        purr_loopback *net = purr_loopback_create(715);
        inputs_seen seen = {.inner = purr_loopback_endpoint(net, 2)};
        purr_server *server = purr_server_create(&(purr_server_desc){.game = &packet_game, .tick_rate = 60,
            .transports = {purr_loopback_endpoint(net, 1)}}, start);
        uint8_t value = 0;
        purr_client *client = purr_client_create(&(purr_client_desc){.game = &packet_game, .sample = held_sample, .user = &value,
            .transport = {.self = &seen, .send = inputs_seen_send, .receive = inputs_seen_receive},
            .server = purr_loopback_address(1), .lead = 1, .lead_frame = true, .changes_only = true}, start);
        PURR_REQUIRE(server && client);
        const uint32_t slow = 975, press = slow + cases[i].delay;
        uint32_t held = 0, first = 0;
        for (uint32_t frame = 0; frame < press + 30; frame++) {
            const double now = start + (frame + 1) / 60.0;
            purr_loopback_set_time(net, now);
            const double extra = frame >= slow ? 2.0 / 60.0 : 0;
            purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.025 + (upload ? 0 : extra)});
            purr_server_update(server, now);
            if (frame == slow) seen.most = seen.count = 0;
            if (frame == slow + 10) PURR_CHECK(!seen.most && seen.count > 0);
            value = frame < 900 ? frame / 10 % 2 : frame >= press && frame < press + 5;
            purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.025 + (upload ? extra : 0)});
            purr_client_update(client, now);
            if (frame >= slow && ((const packet_world *)purr_server_world(server))->input) {
                if (!held) first = frame;
                held++;
            }
        }
        PURR_CHECK(first == press + (upload ? 4u : 2u) && held == 5);
        PURR_CHECK(!purr_client_status_of(client).resyncs);
        purr_client_destroy(client);
        purr_server_destroy(server);
        purr_loopback_destroy(net);
    }
}

// A join nobody answers says where it looked and what to check, and a host that stops answering says it went quiet
// (a timeout was a reason with no words: the trial's Godot join read `reason=1` and nothing more)
PURR_TEST(session_messages_a_join_nobody_answers_names_its_address)
{
    purr_loopback *net = purr_loopback_create(7);
    purr_client *c = purr_client_create(&(purr_client_desc){.game = &packet_game, .transport = purr_loopback_endpoint(net, 2),
        .server = {.kind = PURR_ADDRESS_IPV4, .host = 0x7F000001u, .port = 7777}}, 0);
    PURR_REQUIRE(c != NULL);
    for (double now = 0.0; now < 6.0 && purr_client_status_of(c).state != PURR_SESSION_OFFLINE; now += 0.1) {
        purr_loopback_set_time(net, now);
        purr_client_update(c, now);
    }
    const purr_client_status s = purr_client_status_of(c);
    PURR_CHECK(s.state == PURR_SESSION_OFFLINE && s.reason == PURR_DISCONNECT_TIMED_OUT);
    PURR_CHECK(strcmp(s.message, "Nothing answered at 127.0.0.1:7777 for 5 seconds. Check the host is running there, "
                                 "and that the address and port are right.") == 0);
    purr_client_destroy(c);
    purr_loopback_destroy(net);
}

PURR_TEST(session_messages_a_host_that_goes_quiet_says_so)
{
    packet_peer p = packet_connected_client();
    for (uint32_t i = 0; i < 70; i++) {
        p.now += 0.1;
        purr_loopback_set_time(p.net, p.now);
        purr_client_update(p.client, p.now);
    }
    const purr_client_status s = purr_client_status_of(p.client);
    PURR_CHECK(s.reason == PURR_DISCONNECT_TIMED_OUT && strcmp(s.message, "The host stopped answering.") == 0);
    packet_finish(&p);
}

// A session's join named as the player gave it, from a match of its own: the match it was in goes with nothing said,
// and the join's timeout names the address, said once
PURR_TEST(session_messages_a_join_from_a_match_of_ones_own_says_where_it_looked)
{
    purr_loopback *net = purr_loopback_create(9);
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &packet_game});
    PURR_REQUIRE(s != NULL);
    purr_session_start(s, NULL, 0);
    purr_session_update(s, 0.0);
    purr_session_event e;
    while (purr_session_next_event(s, &e)) {}
    purr_session_name_server(s, "lan-host:7777");
    purr_session_join(s, purr_loopback_endpoint(net, 2), purr_loopback_address(1), 0.0);
    uint32_t disconnected = 0;
    bool replaced = false, timed_out = false;
    for (double now = 0.0; now < 7.0 && !timed_out; now += 0.1) {
        purr_loopback_set_time(net, now);
        purr_session_update(s, now);
        while (purr_session_next_event(s, &e)) {
            replaced |= e.kind == PURR_SESSION_REPLACED_EVENT;
            if (e.kind != PURR_SESSION_DISCONNECTED_EVENT) continue;
            disconnected++;
            if (e.reason == PURR_DISCONNECT_TIMED_OUT) {
                timed_out = true;
                PURR_CHECK(strcmp(e.message, "Nothing answered at lan-host:7777 for 5 seconds. Check the host is running "
                                             "there, and that the address and port are right.") == 0);
            }
        }
    }
    PURR_CHECK(replaced && timed_out && disconnected == 1u); // The timeout alone: no Left before it
    PURR_CHECK(purr_session_status_of(s).disconnects == 1u);
    purr_session_destroy(s);
    purr_loopback_destroy(net);
}

// What a session's Disconnected counts, as every engine's Session.disconnected relays it (purr_embed_status.disconnects):
// a match left for another it starts or joins isn't one, so a menu's label that shows the
// last message keeps it; leaving and failing are, each once, with their reasons
static uint32_t session_drain(purr_session *s, uint32_t *replaced, purr_disconnect_reason *reason)
{
    uint32_t disconnected = 0;
    purr_session_event e;
    while (purr_session_next_event(s, &e)) {
        if (e.kind == PURR_SESSION_REPLACED_EVENT) (*replaced)++;
        if (e.kind != PURR_SESSION_DISCONNECTED_EVENT) continue;
        disconnected++;
        *reason = e.reason;
    }
    return disconnected;
}

PURR_TEST(session_a_match_left_for_another_says_no_disconnected)
{
    purr_loopback *net = purr_loopback_create(9);
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &packet_game});
    PURR_REQUIRE(s != NULL);
    uint32_t replaced = 0;
    purr_disconnect_reason reason = PURR_DISCONNECT_LEFT;
    purr_session_start(s, NULL, 0.0);
    purr_session_update(s, 0.0);
    PURR_CHECK(session_drain(s, &replaced, &reason) == 0u && replaced == 0u); // Nothing to leave
    // Hosting again over its own match
    purr_session_start(s, NULL, 0.1);
    purr_session_update(s, 0.1);
    PURR_CHECK(session_drain(s, &replaced, &reason) == 0u && replaced == 1u);
    PURR_CHECK(purr_session_status_of(s).disconnects == 0u);
    // Joining from it
    purr_session_join(s, purr_loopback_endpoint(net, 2), purr_loopback_address(1), 0.2);
    PURR_CHECK(session_drain(s, &replaced, &reason) == 0u && replaced == 2u);
    PURR_CHECK(purr_session_status_of(s).disconnects == 0u);
    // Leaving is said, with its reason
    purr_session_leave(s);
    PURR_CHECK(session_drain(s, &replaced, &reason) == 1u && reason == PURR_DISCONNECT_LEFT && replaced == 2u);
    PURR_CHECK(purr_session_status_of(s).disconnects == 1u);
    purr_session_leave_for_another(s); // In no match: nothing
    PURR_CHECK(session_drain(s, &replaced, &reason) == 0u && replaced == 2u);
    // A failure from a match is said once, as the failure
    purr_session_start(s, NULL, 0.3);
    purr_session_update(s, 0.3);
    purr_session_fail(s, PURR_DISCONNECT_FAILED);
    PURR_CHECK(session_drain(s, &replaced, &reason) == 1u && reason == PURR_DISCONNECT_FAILED && replaced == 2u);
    PURR_CHECK(purr_session_status_of(s).disconnects == 2u);
    purr_session_destroy(s);
    purr_loopback_destroy(net);
}

static void packet_write_bits(const void *input, const void *previous, purr_bits *b)
{
    const uint8_t now = *(const uint8_t *)input;
    purr_bits_put_bool(b, now != *(const uint8_t *)previous);
    if (now != *(const uint8_t *)previous) purr_bits_put(b, now, 8);
}

static void packet_read_bits(purr_bits *b, const void *previous, void *input)
{
    const bool changed = purr_bits_get_bool(b);
    *(uint8_t *)input = changed ? (uint8_t)purr_bits_get(b, 8) : *(const uint8_t *)previous;
}

// How many of the packets between players have come to a machine since it was last asked
static uint32_t packet_passed_to(purr_transport *t)
{
    uint8_t data[PURR_NET_MTU];
    purr_address from;
    uint32_t passed = 0, size;
    while ((size = t->receive(t->self, &from, data, sizeof data))) passed += size > 3u && data[2] == (0x80u | 13u); // PACKET
    return passed;
}

// A packet that names a player more than once comes to it once, as one that names it once does
PURR_TEST(session_packets_a_packet_comes_once_to_each_it_names)
{
    purr_game game = packet_game;
    game.max_players = 3;
    packet_peer p[3] = {{.net = purr_loopback_create(1234)}};
    p[0].server = purr_server_create(&(purr_server_desc){.game = &game, .wait_for_first = true,
        .transports = {purr_loopback_endpoint(p[0].net, 1)}}, 0);
    PURR_REQUIRE(p[0].server);
    for (uint32_t i = 0; i < 3u; i++) {
        p[i].net = p[0].net;
        p[i].server = p[0].server;
        p[i].nonce = 123u + i;
        p[i].transport = purr_loopback_endpoint(p[0].net, 2u + i);
        purr_writer w = packet_hello(&p[i], p[i].nonce, 0);
        packet_send(&p[i], &w);
        p[i].cookie = purr_server_cookie(p[0].server, (purr_player_id){i + 1u});
        w = packet_client(&p[i], 0, 0, 0);
        packet_send(&p[i], &w);
        PURR_REQUIRE(purr_server_connected(p[0].server, (purr_player_id){i + 1u}));
        w = packet_begin(&p[i], 12); // PACKET_TYPES
        purr_write_u8(&w, 1);
        purr_write_u32(&w, 77u);
        packet_send(&p[i], &w);
    }
    // Whom it names, by index: none is everyone
    static const struct { uint32_t count; uint8_t to[6]; uint32_t second, third; } cases[] = {
        {0, {0}, 1, 1}, {1, {1}, 1, 0}, {2, {1, 2}, 1, 1}, {6, {1, 1, 1, 1, 1, 1}, 1, 0}, {6, {1, 2, 1, 2, 0, 1}, 1, 1},
        {1, {1}, 1, 0}, // The next one comes as well
    };
    for (uint32_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        for (uint32_t handed = 0; handed < 2u; handed++) { // From its sender, or from another of the match's servers
            (void)packet_passed_to(&p[1].transport);
            (void)packet_passed_to(&p[2].transport);
            uint8_t body[32];
            purr_writer b = {body, sizeof body, 0, false, false};
            purr_write_u32(&b, 77u);
            purr_write_varint(&b, cases[i].count);
            for (uint32_t k = 0; k < cases[i].count; k++) purr_write_varint(&b, cases[i].to[k]);
            purr_write_u8(&b, 9);
            if (handed) {
                uint8_t data[40];
                purr_writer w = {data, sizeof data, 0, false, false};
                purr_write_u32(&w, 1u + b.size);
                purr_write_varint(&w, 0); // The first player's
                purr_write_bytes(&w, body, b.size);
                PURR_CHECK(purr_server_hand_packets(p[0].server, data, w.size));
            } else {
                purr_writer w = packet_begin(&p[0], 13); // PACKET
                purr_write_bytes(&w, body, b.size);
                packet_send(&p[0], &w);
            }
            PURR_CHECK(packet_passed_to(&p[1].transport) == cases[i].second);
            PURR_CHECK(packet_passed_to(&p[2].transport) == cases[i].third);
        }
    }
    packet_finish(&p[0]);
}

static void packet_still(void *user, uint32_t tick, void *input) { (void)user, (void)tick; *(uint8_t *)input = 0; }
static bool packet_sure(void *self, const purr_address to) { (void)self, (void)to; return true; }

// The others were told a player's input before its tick, and it sends another for that same tick: the tick has the last one,
// so the others have to be sent it, and nobody's world can be made another than the server's this way. On a connection that
// brings everything, where a tick goes without all that was told of it.
PURR_TEST(session_packets_an_input_sent_again_as_another_splits_no_world)
{
    purr_game game = packet_game;
    game.max_players = 2;
    game.max_input_bytes = 2;
    game.early_inputs = true;
    game.write_input_delta_bits = packet_write_bits;
    game.read_input_delta_bits = packet_read_bits;
    packet_peer p = {.nonce = 123u, .net = purr_loopback_create(1234)};
    p.server_transport = purr_loopback_endpoint(p.net, 1);
    p.server_transport.reliable = packet_sure;
    p.server = purr_server_create(&(purr_server_desc){.game = &game, .wait_for_first = true, .transports = {p.server_transport}}, 0);
    p.transport = purr_loopback_endpoint(p.net, 2);
    purr_writer w = packet_hello(&p, 123u, 0);
    packet_send(&p, &w);
    p.cookie = purr_server_cookie(p.server, (purr_player_id){1});
    purr_transport other = purr_loopback_endpoint(p.net, 3);
    other.reliable = packet_sure;
    p.client = purr_client_create(&(purr_client_desc){.game = &game, .transport = other, .server = purr_loopback_address(1),
        .sample = packet_still, .lead = 2}, 0);
    PURR_REQUIRE(p.server && p.cookie && p.client);
    uint32_t told = 0, ran = 0;
    for (uint32_t step = 0; step < 1200; step++) {
        p.now += 1.0 / 240.0;
        purr_loopback_set_time(p.net, p.now);
        const uint32_t tick = purr_server_tick(p.server);
        if (step % 4u == 2u) { // Two ticks' inputs, each a tick after it went first: every eighth is another by then
            w = packet_client(&p, tick, 2, 2);
            packet_input(&w, (uint8_t)((tick + 2u) % 8u ? (tick + 2u) % 100u : 100u + tick % 100u));
            packet_input(&w, (uint8_t)((tick + 3u) % 100u));
            packet_send(&p, &w);
        }
        purr_address from;
        while (p.transport.receive(p.transport.self, &from, p.data, sizeof p.data)) {}
        purr_server_update(p.server, p.now);
        purr_client_update(p.client, p.now);
        const packet_world *server = purr_server_world(p.server), *shown = purr_client_world(p.client);
        const purr_client_status status = purr_client_status_of(p.client);
        if (step < 400 || !server || !shown || status.state != PURR_SESSION_CONNECTED) continue;
        ran += server->input >= 100u;
        const uint32_t of = shown->ticks - 1u; // Whose input it shows
        told += of % 8u == 0 && shown->ticks > server->ticks && shown->input == of % 100u;
    }
    const purr_client_status status = purr_client_status_of(p.client);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_server_tick(p.server) - status.verified_tick < 10u);
    PURR_CHECK(status.resyncs == 0 && status.world_resends == 0);
    PURR_CHECK(ran > 40 && told > 40); // The second ones went in, and the first ones were told
    packet_finish(&p);
}
