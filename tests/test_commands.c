#include <stdlib.h>
#include <string.h>

#include "purr/session.h"
#include "purr/sha256.h"
#include "purr_test.h"

// A small plain-data game isolates session delivery from generated code.
// The order includes the execution tick, so replay at another tick differs.
#define COMMAND_PLAYERS 4u
typedef struct command_world {
    uint32_t ticks;
    uint32_t joined;
    uint32_t left;
    uint32_t sequence[COMMAND_PLAYERS];
    uint32_t count[COMMAND_PLAYERS];
    uint32_t total[COMMAND_PLAYERS];
    uint64_t order;
} command_world;

static void command_start(void *world, float dt, const void *start, uint32_t seed)
{
    (void)dt;
    (void)start;
    (void)seed;
    memset(world, 0, sizeof(command_world));
}

static void command_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    ((command_world *)world)->ticks++;
}

static void command_copy(void *to, const void *from)
{
    memcpy(to, from, sizeof(command_world));
}

static bool command_migrate(void *user, const void *from, void *to);

static uint64_t command_hash(const void *world)
{
    const uint8_t *data = world;
    uint64_t hash = 14695981039346656037ull;
    for (size_t i = 0; i < sizeof(command_world); i++) hash = (hash ^ data[i]) * 1099511628211ull;
    return hash;
}

static uint32_t command_pack(const void *world, uint8_t *out, uint32_t capacity)
{
    if (out && capacity >= sizeof(command_world)) memcpy(out, world, sizeof(command_world));
    return (uint32_t)sizeof(command_world);
}

static bool command_unpack(void *world, const uint8_t *data, uint32_t size)
{
    if (size != sizeof(command_world)) return false;
    memcpy(world, data, size);
    return true;
}

static uint8_t *command_pack_delta(const void *world, const void *base, const uint8_t *need, uint32_t need_size,
                                  bool assets, uint32_t *size)
{
    (void)base;
    (void)need;
    (void)need_size;
    (void)assets;
    *size = (uint32_t)sizeof(command_world);
    uint8_t *data = malloc(*size);
    if (data) memcpy(data, world, *size);
    return data;
}

static bool command_unpack_delta(void *world, const void *base, const uint8_t *data, uint32_t size)
{
    (void)base;
    return command_unpack(world, data, size);
}

static void command_joined(void *world, purr_player_id player)
{
    (void)player;
    ((command_world *)world)->joined++;
}

static void command_left(void *world, purr_player_id player)
{
    (void)player;
    ((command_world *)world)->left++;
}

// Every command of this game is in the default channel
static bool command_check(const uint8_t *data, uint32_t size, uint32_t *channel)
{
    if (!data || size < 2u || size > PURR_COMMAND_BYTES || data[0] != 0xA5u) return false;
    for (uint32_t i = 2; i < size; i++) {
        if (data[i] != 0xCCu) return false;
    }
    if (channel) *channel = 0;
    return true;
}

static uint32_t command_sequence(const void *world, purr_player_id player, uint32_t channel)
{
    const int32_t index = purr_player_index(player);
    return channel == 0 && index >= 0 && (uint32_t)index < COMMAND_PLAYERS ? ((const command_world *)world)->sequence[index] : 0u;
}

static bool command_receive(void *world, purr_player_id sender, uint32_t channel, uint32_t sequence, const uint8_t *data,
                            uint32_t size)
{
    command_world *w = world;
    const int32_t player = purr_player_index(sender);
    if (channel != 0 || player < 0 || (uint32_t)player >= COMMAND_PLAYERS || !command_check(data, size, NULL)
        || w->sequence[player] == UINT32_MAX || sequence != w->sequence[player] + 1u) return false;
    w->sequence[player] = sequence;
    // The phase request carries the tick at which the arm becomes idle.
    if (size == 3 && w->ticks < data[1]) return true;
    if (data[1] == 0) return true; // A game rejection still consumes this request
    w->count[player]++;
    w->total[player] += data[1];
    w->order = w->order * 65599u + sender.id * 257u + data[1] + (uint64_t)w->ticks * 17u;
    return true;
}

static const purr_game command_game = {
    .hash = 0xC04D,
    .world_size = sizeof(command_world),
    .start = command_start,
    .tick = command_tick,
    .copy_world = command_copy,
    .hash_world = command_hash,
    .pack_world = command_pack,
    .unpack_world = command_unpack,
    .pack_delta = command_pack_delta,
    .unpack_delta = command_unpack_delta,
    .player_joined = command_joined,
    .player_left = command_left,
    .check_command = command_check,
    .command_sequence = command_sequence,
    .command = command_receive,
    .max_players = COMMAND_PLAYERS,
    .host_migration = true,
};

static purr_loopback *command_net;
static purr_server *command_server;
static purr_client *command_clients[2];
static double command_now;
static purr_transport command_wrapped;
static uint32_t command_nonce;

static void command_capture_hello(const void *data, uint32_t size)
{
    purr_reader r = {data, size, 0, false};
    (void)purr_read_u16(&r);
    if (purr_read_u8(&r) & 0x80u) return; // A connected packet's next byte belongs to its tag.
    if (purr_read_u8(&r) == 1u) { // HELLO carries this connection attempt's nonce
        (void)purr_read_u64(&r);
        (void)purr_read_bytes(&r, 32);
        const uint32_t nonce = purr_read_u32(&r);
        if (!r.failed) command_nonce = nonce;
    }
}

static void command_capture_send(void *user, purr_address to, const void *data, uint32_t size)
{
    (void)user;
    command_capture_hello(data, size);
    command_wrapped.send(command_wrapped.self, to, data, size);
}

static uint32_t command_capture_receive(void *user, purr_address *from, void *data, uint32_t capacity)
{
    (void)user;
    return command_wrapped.receive(command_wrapped.self, from, data, capacity);
}

static void command_setup_lead(purr_net_conditions conditions, uint32_t lead)
{
    command_nonce = 0;
    command_now = 0;
    command_net = purr_loopback_create(75213);
    purr_loopback_set_conditions(command_net, conditions);
    command_server = purr_server_create(&(purr_server_desc){.game = &command_game,
        .transports = {purr_loopback_endpoint(command_net, 1)}}, command_now);
    for (uint32_t i = 0; i < 2u; i++) {
        purr_transport transport = purr_loopback_endpoint(command_net, i + 2u);
        if (i == 0) {
            command_wrapped = transport;
            transport = (purr_transport){.send = command_capture_send, .receive = command_capture_receive};
        }
        command_clients[i] = purr_client_create(&(purr_client_desc){.game = &command_game,
            .transport = transport, .server = purr_loopback_address(1), .lead = lead}, command_now);
    }
}

static void command_setup(purr_net_conditions conditions)
{
    command_setup_lead(conditions, 2);
}

static void command_run(double seconds)
{
    const double until = command_now + seconds;
    while (command_now < until) {
        command_now += 0.01;
        purr_loopback_set_time(command_net, command_now);
        for (uint32_t i = 0; i < 2u; i++) purr_client_update(command_clients[i], command_now);
        purr_server_update(command_server, command_now);
    }
}

static void command_finish(void)
{
    for (uint32_t i = 0; i < 2u; i++) purr_client_destroy(command_clients[i]);
    purr_server_destroy(command_server);
    purr_loopback_destroy(command_net);
}

PURR_TEST(commands_one_tap_survives_a_packet_stall)
{
    const purr_net_conditions normal = {.latency = 0.08};
    command_setup(normal);
    command_run(2.0);
    const uint32_t slot = purr_client_status_of(command_clients[1]).player.id - 1u;
    PURR_REQUIRE(slot < COMMAND_PLAYERS);
    purr_loopback_set_conditions(command_net, (purr_net_conditions){.latency = 0.68});
    const uint8_t tap[] = {0xA5, 1};
    PURR_REQUIRE(purr_client_send_command(command_clients[1], tap, sizeof tap));
    command_run(0.6);
    const command_world *server = purr_server_world(command_server);
    PURR_CHECK(server->sequence[slot] == 0);
    purr_loopback_set_conditions(command_net, normal);
    command_run(2.0);
    server = purr_server_world(command_server);
    PURR_CHECK(server->sequence[slot] == 1 && server->count[slot] == 1);
    for (unsigned i = 0; i < 2; i++) {
        const command_world *verified = purr_client_verified_world(command_clients[i]);
        PURR_REQUIRE(verified);
        PURR_CHECK(verified->count[slot] == 1 && verified->order == server->order);
        PURR_CHECK(purr_client_status_of(command_clients[i]).resyncs == 0);
    }
    command_finish();
}

PURR_TEST(commands_can_reach_a_busy_server_before_the_predicted_phase)
{
    command_setup_lead((purr_net_conditions){0}, 8);
    purr_client *client = command_clients[0];
    const command_world *shown = NULL;
    for (unsigned i = 0; i < 300; i++) {
        command_run(0.01);
        shown = purr_client_world(client);
        if (shown && shown->ticks >= 90) break;
    }
    PURR_REQUIRE(shown && shown->ticks >= 90);
    const uint32_t slot = purr_client_status_of(client).player.id - 1u;
    PURR_REQUIRE(slot < COMMAND_PLAYERS);
    const uint8_t request[] = {0xA5, 90, 0xCC};
    PURR_REQUIRE(purr_client_send_command(client, request, sizeof request));
    const command_world *server = NULL;
    for (unsigned i = 0; i < 30; i++) {
        command_run(0.01);
        server = purr_server_world(command_server);
        if (server->sequence[slot]) break;
    }
    PURR_CHECK(server->ticks < 90 && server->sequence[slot] == 1 && server->count[slot] == 0);
    command_run(0.5);
    const command_world *verified = purr_client_verified_world(client);
    PURR_REQUIRE(verified && verified->ticks >= 90);
    PURR_CHECK(verified->sequence[slot] == 1 && verified->count[slot] == 0);
    PURR_REQUIRE(purr_client_send_command(client, request, sizeof request));
    command_run(0.5);
    server = purr_server_world(command_server);
    PURR_CHECK(server->sequence[slot] == 2 && server->count[slot] == 1);
    for (unsigned i = 0; i < 2; i++) {
        verified = purr_client_verified_world(command_clients[i]);
        PURR_REQUIRE(verified);
        PURR_CHECK(verified->count[slot] == 1 && verified->order == server->order);
        PURR_CHECK(purr_client_status_of(command_clients[i]).resyncs == 0);
    }
    command_finish();
}

PURR_TEST(commands_survive_loss_and_reordering_without_input)
{
    command_setup((purr_net_conditions){.latency = 0.08, .jitter = 0.06, .loss = 0.3});
    command_run(2.0);
    for (uint32_t p = 0; p < 2u; p++) {
        PURR_REQUIRE(purr_client_status_of(command_clients[p]).state == PURR_SESSION_CONNECTED);
        for (uint8_t value = 1; value <= 32u; value++) {
            uint8_t data[] = {0xA5, value};
            PURR_CHECK(purr_client_send_command(command_clients[p], data, sizeof data));
            data[1] = 0; // The pending queue owns a copy
        }
        const uint8_t full[] = {0xA5, 99};
        PURR_CHECK(!purr_client_send_command(command_clients[p], full, sizeof full));
    }
    command_run(5.0);
    const command_world *server = purr_server_world(command_server);
    for (uint32_t p = 0; p < 2u; p++) {
        const purr_client_status status = purr_client_status_of(command_clients[p]);
        const uint32_t slot = status.player.id - 1u;
        PURR_CHECK(server->sequence[slot] == 32u);
        PURR_CHECK(server->count[slot] == 32u);
        PURR_CHECK(server->total[slot] == 528u);
        const command_world *verified = purr_client_verified_world(command_clients[p]);
        PURR_REQUIRE(verified);
        PURR_CHECK(verified->order == server->order);
        PURR_CHECK(status.resyncs == 0 && status.world_resends == 0);
        const uint8_t again[] = {0xA5, 1};
        PURR_CHECK(purr_client_send_command(command_clients[p], again, sizeof again));
    }
    command_run(2.0);
    for (uint32_t p = 0; p < 2u; p++) {
        const uint32_t slot = purr_client_status_of(command_clients[p]).player.id - 1u;
        PURR_CHECK(((const command_world *)purr_server_world(command_server))->count[slot] == 33u);
    }
    command_finish();
}

PURR_TEST(commands_are_bounded_and_rejections_consume_the_sequence)
{
    command_setup((purr_net_conditions){0});
    const uint8_t good[] = {0xA5, 7};
    PURR_CHECK(!purr_client_send_command(command_clients[0], good, sizeof good)); // Connecting
    command_run(0.5);
    uint8_t data[PURR_COMMAND_BYTES + 1u];
    memset(data, 0xCC, sizeof data);
    data[0] = 0xA5;
    data[1] = 3;
    PURR_CHECK(!purr_client_send_command(command_clients[0], data, sizeof data));
    PURR_CHECK(!purr_client_send_command(command_clients[0], NULL, 2));
    PURR_CHECK(!purr_client_send_command(command_clients[0], data, 0));
    data[0] = 0;
    PURR_CHECK(!purr_client_send_command(command_clients[0], data, 2));
    data[0] = 0xA5;
    PURR_CHECK(purr_client_send_command(command_clients[0], data, PURR_COMMAND_BYTES));
    const uint8_t reject[] = {0xA5, 0};
    PURR_CHECK(purr_client_send_command(command_clients[0], reject, sizeof reject));
    PURR_CHECK(purr_client_send_command(command_clients[0], good, sizeof good));
    command_run(1.0);
    const uint32_t slot = purr_client_status_of(command_clients[0]).player.id - 1u;
    const command_world *world = purr_server_world(command_server);
    PURR_CHECK(world->sequence[slot] == 3u);
    PURR_CHECK(world->count[slot] == 2u);
    PURR_CHECK(world->total[slot] == 10u);
    PURR_CHECK(purr_client_status_of(command_clients[0]).resyncs == 0 && purr_client_status_of(command_clients[0]).world_resends == 0);
    command_finish();
}

PURR_TEST(commands_pending_before_a_new_match_do_not_cross_into_it)
{
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &command_game});
    purr_session_start(s, NULL, 0);
    for (int i = 0; i < 50; i++) purr_session_update(s, (double)i / 60.0);
    const uint8_t data[] = {0xA5, 4};
    PURR_REQUIRE(purr_session_send_command(s, data, sizeof data));
    purr_session_start(s, NULL, 1.0);
    for (int i = 0; i < 50; i++) purr_session_update(s, 1.0 + (double)i / 60.0);
    const command_world *world = purr_session_server_world(s);
    PURR_REQUIRE(world);
    PURR_CHECK(world->count[0] == 0 && world->sequence[0] == 0);
    purr_session_leave(s);
    PURR_CHECK(!purr_session_send_command(s, data, sizeof data));
    purr_session_destroy(s);
}

static uint64_t command_session_tag(const uint64_t cookie, const uint32_t nonce)
{
    return cookie ^ purr_hash_end(PURR_HASH_START ^ ((uint64_t)nonce * 0x9E3779B97F4A7C15ull));
}

static void command_raw(uint32_t nonce, uint32_t sequence, const uint8_t *data, uint32_t bytes, bool extra)
{
    uint8_t packet[PURR_NET_MTU];
    purr_writer w = {packet, sizeof packet, 0, false, false};
    purr_write_u16(&w, 0x5449);
    purr_write_u8(&w, (uint8_t)(0x80u | 9u)); // MSG_COMMAND: connected header, no sender supplied
    purr_write_u64(&w, command_session_tag(purr_client_status_of(command_clients[0]).cookie, nonce));
    purr_write_varint(&w, sequence);
    purr_write_varint(&w, bytes);
    if (data) purr_write_bytes(&w, data, bytes);
    if (extra) purr_write_u8(&w, 0);
    command_wrapped.send(command_wrapped.self, purr_loopback_address(1), packet, w.size);
}

PURR_TEST(commands_reject_wrong_attempt_and_malformed_packets_then_deduplicate)
{
    command_setup((purr_net_conditions){0});
    command_run(0.5);
    PURR_REQUIRE(command_nonce);
    // A connected tag can happen to start with MSG_HELLO. Even a long payload must leave the nonce alone.
    const uint32_t attempt = command_nonce;
    const uint8_t connected[48] = {0x49, 0x54, 0x85, 1};
    command_capture_hello(connected, sizeof connected);
    PURR_REQUIRE(command_nonce == attempt);
    const uint8_t bad[] = {0, 55};
    const uint8_t good[] = {0xA5, 5};
    command_raw(command_nonce ^ 1u, 1, good, sizeof good, false);
    command_raw(command_nonce, 1, bad, sizeof bad, false);
    command_raw(command_nonce, 1, NULL, PURR_COMMAND_BYTES + 1u, false);
    command_raw(command_nonce, 1, good, sizeof good, true);
    command_raw(command_nonce, PURR_COMMAND_PENDING + 1u, good, sizeof good, false);
    command_run(0.1);
    const uint32_t slot = purr_client_status_of(command_clients[0]).player.id - 1u;
    PURR_CHECK(((const command_world *)purr_server_world(command_server))->sequence[slot] == 0);
    command_raw(command_nonce, 2, good, sizeof good, false); // Waits for the missing first one
    command_run(0.1);
    PURR_CHECK(((const command_world *)purr_server_world(command_server))->count[slot] == 0);
    command_raw(command_nonce, 1, good, sizeof good, false);
    command_run(0.3);
    command_raw(command_nonce, 1, good, sizeof good, false);
    command_raw(command_nonce, 2, good, sizeof good, false);
    command_run(0.3);
    const command_world *world = purr_server_world(command_server);
    PURR_CHECK(world->sequence[slot] == 2u);
    PURR_CHECK(world->count[slot] == 2u && world->total[slot] == 10u);
    const uint32_t other = purr_client_status_of(command_clients[1]).player.id - 1u;
    PURR_CHECK(world->sequence[other] == 0 && world->count[other] == 0);
    PURR_CHECK(purr_client_status_of(command_clients[0]).resyncs == 0 && purr_client_status_of(command_clients[0]).world_resends == 0);
    command_finish();
}

typedef struct migration_transport {
    purr_transport inner;
    bool block_commands;
    bool block_frames;
} migration_transport;

static void migration_send(void *user, purr_address to, const void *data, uint32_t size)
{
    migration_transport *t = user;
    if (t->block_commands && size >= 3u && ((const uint8_t *)data)[2] == (0x80u | 9u)) return;
    t->inner.send(t->inner.self, to, data, size);
}

static uint32_t migration_receive(void *user, purr_address *from, void *data, uint32_t capacity)
{
    migration_transport *t = user;
    uint32_t size;
    while ((size = t->inner.receive(t->inner.self, from, data, capacity)) > 0) {
        if (!t->block_frames || size < 3u || ((const uint8_t *)data)[2] != (0x80u | 6u)) return size;
    }
    return 0;
}

static purr_loopback *migration_net;
static purr_session *migration_sessions[3];
static migration_transport migration_transports[2];
static double migration_now;

static void migration_run(double seconds)
{
    const double until = migration_now + seconds;
    while (migration_now < until) {
        migration_now += 0.01;
        purr_loopback_set_time(migration_net, migration_now);
        for (int i = 0; i < 3; i++) purr_session_update(migration_sessions[i], migration_now);
    }
}

static void migration_setup_with(purr_identity_fn identity)
{
    migration_now = 0;
    migration_net = purr_loopback_create(367);
    memset(migration_transports, 0, sizeof migration_transports);
    for (int i = 0; i < 3; i++) migration_sessions[i] = purr_session_create(&(purr_session_desc){
        .game = &command_game, .identity = identity});
    purr_session_start(migration_sessions[0], NULL, 0);
    if (identity) {
        migration_run(0.1);
        PURR_REQUIRE(purr_session_bind_host(migration_sessions[0], "original", 8));
        PURR_CHECK(!purr_session_bind_host(migration_sessions[0], "other", 5));
    }
    purr_session_open(migration_sessions[0], purr_loopback_endpoint(migration_net, 1));
    purr_session_set_room(migration_sessions[0], "ABCDEF", "key");
    for (int i = 0; i < 2; i++) {
        migration_transports[i].inner = purr_loopback_endpoint(migration_net, (uint32_t)i + 2u);
        purr_session_join(migration_sessions[i + 1], (purr_transport){.self = &migration_transports[i],
            .send = migration_send, .receive = migration_receive}, purr_loopback_address(1), 0);
    }
    migration_run(2.0); // The host's handover record has reached both players
}

static void migration_setup(void)
{
    migration_setup_with(NULL);
}

static void migration_finish(void)
{
    for (int i = 0; i < 3; i++) purr_session_destroy(migration_sessions[i]);
    purr_loopback_destroy(migration_net);
}

// The test host's accepted accounts. Endpoint 5 has proved the same account as 2 on a fresh machine.
static purr_identity migration_account(void *user, uint32_t transport, purr_address peer, uint8_t identity[32])
{
    (void)user;
    (void)transport;
    if (peer.host == 6u) purr_sha256_of("original", 8, identity);
    else memset(identity, peer.host == 5u ? 2 : (int)peer.host, 32);
    return PURR_IDENTITY_KNOWN;
}

PURR_TEST(commands_migration_recovers_verified_guests_without_a_cookie)
{
    migration_setup_with(migration_account);
    const purr_player_id host = purr_session_status_of(migration_sessions[0]).client.player;
    const purr_player_id away = purr_session_status_of(migration_sessions[1]).client.player;
    const purr_player_id successor = purr_session_status_of(migration_sessions[2]).client.player;
    uint8_t before[32], after[32];
    purr_server *server = purr_session_server(migration_sessions[0]);
    // The account can reclaim an absent slot, but cannot take over a live host.
    purr_session *duplicate = purr_session_create(&(purr_session_desc){.game = &command_game});
    purr_session_join(duplicate, purr_loopback_endpoint(migration_net, 6), purr_loopback_address(1), migration_now);
    for (int i = 0; i < 50; i++) {
        purr_session_update(duplicate, migration_now);
        migration_run(0.01);
    }
    PURR_CHECK(purr_session_status_of(duplicate).client.reason == PURR_DISCONNECT_DENIED);
    purr_session_destroy(duplicate);
    PURR_REQUIRE(purr_server_player_identity(server, host, before));
    PURR_REQUIRE(purr_server_player_identity(server, successor, before));
    purr_session_leave(migration_sessions[1]);
    migration_run(1.5); // The next handover has an absent guest, not a third active player.
    purr_session_leave(migration_sessions[0]);
    migration_run(0.1);
    purr_session_take_over(migration_sessions[2], purr_loopback_endpoint(migration_net, 4), migration_now);
    migration_run(0.5);
    server = purr_session_server(migration_sessions[2]);
    PURR_REQUIRE(server && purr_session_status_of(migration_sessions[2]).client.player.id == successor.id);
    PURR_REQUIRE(purr_server_player_identity(server, successor, after));
    PURR_CHECK(memcmp(before, after, 32) == 0);
    PURR_CHECK(purr_server_player_identity(server, host, after));
    // The original host proves the same account on a fresh endpoint without a cookie.
    purr_session_destroy(migration_sessions[0]);
    migration_sessions[0] = purr_session_create(&(purr_session_desc){.game = &command_game, .identity = migration_account});
    purr_session_join(migration_sessions[0], purr_loopback_endpoint(migration_net, 6), purr_loopback_address(4), migration_now);
    migration_run(0.5);
    const purr_client_status fresh = purr_session_status_of(migration_sessions[0]).client;
    PURR_REQUIRE(fresh.state == PURR_SESSION_CONNECTED && fresh.player.id == host.id && fresh.player.id != away.id);
    purr_session_destroy(migration_sessions[1]);
    migration_sessions[1] = purr_session_create(&(purr_session_desc){.game = &command_game, .identity = migration_account});
    purr_session_join(migration_sessions[1], purr_loopback_endpoint(migration_net, 5), purr_loopback_address(4), migration_now);
    migration_run(1.0);
    const purr_client_status returned = purr_session_status_of(migration_sessions[1]).client;
    PURR_CHECK(returned.state == PURR_SESSION_CONNECTED && returned.player.id == away.id && returned.cookie != 0);
    migration_finish();
}

PURR_TEST(commands_unconfirmed_survive_host_migration_and_applied_ones_are_not_repeated)
{
    migration_setup();
    for (int i = 0; i < 3; i++) {
        PURR_REQUIRE(purr_session_status_of(migration_sessions[i]).client.state == PURR_SESSION_CONNECTED);
    }
    const uint32_t first = purr_session_status_of(migration_sessions[1]).client.player.id - 1u;
    const uint32_t second = purr_session_status_of(migration_sessions[2]).client.player.id - 1u;
    migration_transports[0].block_frames = true; // Its request applies, but it never hears that tick
    migration_transports[1].block_commands = true; // The next host's request never reaches the old host
    const uint8_t a[] = {0xA5, 11};
    const uint8_t b[] = {0xA5, 22};
    PURR_REQUIRE(purr_session_send_command(migration_sessions[1], a, sizeof a));
    PURR_REQUIRE(purr_session_send_command(migration_sessions[2], b, sizeof b));
    migration_run(0.3);
    const command_world *old = purr_session_server_world(migration_sessions[0]);
    PURR_REQUIRE(old);
    PURR_CHECK(old->count[first] == 1u && old->count[second] == 0);
    PURR_CHECK(((const command_world *)purr_session_view(migration_sessions[1]).verified)->sequence[first] == 0);
    PURR_CHECK(((const command_world *)purr_session_view(migration_sessions[2]).verified)->sequence[first] == 1u);
    purr_session_leave(migration_sessions[0]);
    migration_run(0.1);
    char code[PURR_ROOM_CODE_LENGTH + 1];
    char key[PURR_ROOM_KEY_LENGTH + 1];
    PURR_REQUIRE(purr_session_migrating(migration_sessions[1], code, key));
    PURR_REQUIRE(purr_session_migrating(migration_sessions[2], code, key));
    purr_session_take_over(migration_sessions[2], purr_loopback_endpoint(migration_net, 4), migration_now);
    purr_session_join(migration_sessions[1], purr_loopback_endpoint(migration_net, 5), purr_loopback_address(4), migration_now);
    migration_run(1.0);
    const command_world *next = purr_session_server_world(migration_sessions[2]);
    PURR_REQUIRE(next);
    PURR_CHECK(next->count[first] == 1u && next->total[first] == 11u);
    PURR_CHECK(next->count[second] == 1u && next->total[second] == 22u);
    PURR_CHECK(next->sequence[first] == 1u && next->sequence[second] == 1u);
    PURR_CHECK(purr_session_status_of(migration_sessions[1]).client.resyncs == 0 && purr_session_status_of(migration_sessions[1]).client.world_resends == 0);
    PURR_CHECK(purr_session_status_of(migration_sessions[2]).client.resyncs == 0 && purr_session_status_of(migration_sessions[2]).client.world_resends == 0);

    // Even while between hosts, an incompatible reload must purge the stale
    // client's serialized intent. The plain-data layout stays the same here
    // so this checks only the command queue's schema lifetime.
    PURR_REQUIRE(purr_session_send_command(migration_sessions[1], a, sizeof a));
    purr_session_leave(migration_sessions[2]);
    migration_run(0.1);
    PURR_REQUIRE(purr_session_migrating(migration_sessions[1], code, key));
    purr_game changed = command_game;
    changed.hash++;
    PURR_REQUIRE(purr_session_migrate(migration_sessions[1], &changed, command_migrate, NULL));
    purr_session_take_over(migration_sessions[1], purr_loopback_endpoint(migration_net, 6), migration_now);
    migration_run(0.5);
    next = purr_session_server_world(migration_sessions[1]);
    PURR_REQUIRE(next);
    PURR_CHECK(next->sequence[first] == 1u && next->count[first] == 1u && next->total[first] == 11u);
    migration_finish();
}

PURR_TEST(commands_rebase_pending_intent_when_the_next_host_verified_less)
{
    migration_setup();
    const uint32_t sender = purr_session_status_of(migration_sessions[1]).client.player.id - 1u;
    migration_transports[1].block_frames = true; // The next host keeps an older verified world
    const uint8_t first[] = {0xA5, 3};
    const uint8_t pending[] = {0xA5, 7};
    PURR_REQUIRE(purr_session_send_command(migration_sessions[1], first, sizeof first));
    migration_run(0.3);
    PURR_CHECK(((const command_world *)purr_session_view(migration_sessions[1]).verified)->sequence[sender] == 1u);
    PURR_CHECK(((const command_world *)purr_session_view(migration_sessions[2]).verified)->sequence[sender] == 0);
    migration_transports[0].block_commands = true;
    PURR_REQUIRE(purr_session_send_command(migration_sessions[1], pending, sizeof pending));
    purr_session_leave(migration_sessions[0]);
    migration_run(0.1);
    char code[PURR_ROOM_CODE_LENGTH + 1];
    char key[PURR_ROOM_KEY_LENGTH + 1];
    PURR_REQUIRE(purr_session_migrating(migration_sessions[1], code, key));
    PURR_REQUIRE(purr_session_migrating(migration_sessions[2], code, key));
    purr_session_take_over(migration_sessions[2], purr_loopback_endpoint(migration_net, 4), migration_now);
    purr_session_join(migration_sessions[1], purr_loopback_endpoint(migration_net, 5), purr_loopback_address(4), migration_now);
    migration_run(1.0);
    const command_world *world = purr_session_server_world(migration_sessions[2]);
    PURR_REQUIRE(world);
    PURR_CHECK(world->sequence[sender] == 1u);
    PURR_CHECK(world->count[sender] == 1u && world->total[sender] == 7u);
    migration_finish();
}

PURR_TEST(commands_sequences_do_not_wrap)
{
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &command_game});
    command_world world = {0};
    world.sequence[0] = UINT32_MAX;
    purr_player_set players = {0};
    purr_players_add(&players, 0);
    purr_session_start_from(s, &world, players, 0);
    for (int i = 0; i < 50; i++) purr_session_update(s, (double)i / 60.0);
    PURR_REQUIRE(purr_session_status_of(s).client.state == PURR_SESSION_CONNECTED);
    const uint8_t data[] = {0xA5, 9};
    PURR_CHECK(!purr_session_send_command(s, data, sizeof data));
    PURR_CHECK(((const command_world *)purr_session_server_world(s))->sequence[0] == UINT32_MAX);
    purr_session_destroy(s);
}

static bool command_migrate(void *user, const void *from, void *to)
{
    (void)user;
    command_copy(to, from);
    return true;
}

PURR_TEST(commands_hot_reload_keeps_compatible_bytes_and_discards_another_layout)
{
    purr_game compatible = command_game;
    purr_game changed = command_game;
    changed.hash++;
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &command_game});
    purr_session_start(s, NULL, 0);
    for (int i = 0; i < 50; i++) purr_session_update(s, (double)i / 60.0);
    const uint8_t keep[] = {0xA5, 2};
    const uint8_t discard[] = {0xA5, 7};
    PURR_REQUIRE(purr_session_send_command(s, keep, sizeof keep));
    purr_session_set_game(s, &compatible);
    for (int i = 50; i < 80; i++) purr_session_update(s, (double)i / 60.0);
    PURR_CHECK(((const command_world *)purr_session_server_world(s))->total[0] == 2u);
    PURR_REQUIRE(purr_session_send_command(s, discard, sizeof discard));
    PURR_REQUIRE(purr_session_migrate(s, &changed, command_migrate, NULL));
    for (int i = 80; i < 110; i++) purr_session_update(s, (double)i / 60.0);
    const command_world *world = purr_session_server_world(s);
    PURR_CHECK(world->sequence[0] == 1u && world->count[0] == 1u && world->total[0] == 2u);
    PURR_REQUIRE(purr_session_send_command(s, keep, sizeof keep));
    for (int i = 110; i < 140; i++) purr_session_update(s, (double)i / 60.0);
    world = purr_session_server_world(s);
    PURR_CHECK(world->sequence[0] == 2u && world->count[0] == 2u && world->total[0] == 4u);
    purr_session_destroy(s);

    // A remote server can have dispatched the old bytes before this client
    // verified them. Purging those bytes must not reuse their request ID.
    migration_setup();
    const uint32_t sender = purr_session_status_of(migration_sessions[1]).client.player.id - 1u;
    migration_transports[0].block_frames = true;
    PURR_REQUIRE(purr_session_send_command(migration_sessions[1], keep, sizeof keep));
    migration_run(0.3);
    PURR_CHECK(((const command_world *)purr_session_server_world(migration_sessions[0]))->sequence[sender] == 1u);
    PURR_CHECK(((const command_world *)purr_session_view(migration_sessions[1]).verified)->sequence[sender] == 0);
    PURR_REQUIRE(purr_session_migrate(migration_sessions[0], &changed, command_migrate, NULL));
    PURR_REQUIRE(purr_session_migrate(migration_sessions[1], &changed, command_migrate, NULL));
    PURR_CHECK(!purr_session_send_command(migration_sessions[1], keep, sizeof keep));
    migration_transports[0].block_frames = false;
    migration_run(0.3);
    PURR_REQUIRE(purr_session_send_command(migration_sessions[1], keep, sizeof keep));
    migration_run(0.3);
    world = purr_session_server_world(migration_sessions[0]);
    PURR_CHECK(world->sequence[sender] == 2u && world->count[sender] == 2u && world->total[sender] == 4u);
    migration_finish();
}
