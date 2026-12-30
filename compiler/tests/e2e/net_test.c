#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// A server and players on one loopback network, in made-up time: frames of
// uneven length, and a network that loses, delays and reorders datagrams.
// Clients check every tick's hash against the server's, so a client that
// never had to ask for the world again kept the server's world exactly.

static purr_loopback *net;
static purr_server *server;
static purr_client *clients[3];
static int who[3] = {0, 1, 2};
static double now;

// Whether two worlds hold the same: the same bytes (purr_world_pack, which
// leaves out where their pages are), and the same hash.
static bool same(const void *a, const void *b)
{
    const uint32_t size = purr_world_pack(a, NULL, 0);
    if (purr_world_pack(b, NULL, 0) != size) return false;
    uint8_t *x = malloc(size);
    uint8_t *y = malloc(size);
    purr_world_pack(a, x, size);
    purr_world_pack(b, y, size);
    const bool equal = memcmp(x, y, size) == 0;
    free(x);
    free(y);
    return equal && purr_world_hash(a) == purr_world_hash(b);
}

// Each player's input, from the tick: it changes every so often, as a player's does.
static void sample(void *user, const uint32_t tick, void *input)
{
    const int player = *(const int *)user;
    Controls *c = input;
    *c = (Controls){0};
    c->move = purr_f2((float)((tick / 20u + (uint32_t)player) % 3u) - 1.0f, (tick / 33u) % 2u ? 1.0f : 0.0f);
    c->jump = (tick + (uint32_t)player * 7u) % 45u < 5u;
}

static void start_at(const uint32_t tick_rate, const purr_net_conditions conditions, const uint64_t seed)
{
    now = 0.0;
    net = purr_loopback_create(seed);
    purr_loopback_set_conditions(net, conditions);
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = tick_rate, .transports = {purr_loopback_endpoint(net, 1)}};
    server = purr_server_create(&desc, now);
    memset(clients, 0, sizeof clients);
}

static void start(const purr_net_conditions conditions, const uint64_t seed)
{
    start_at(60, conditions, seed);
}

static purr_client *join(const int number)
{
    const purr_client_desc desc = {
        .game = &purr_game_api,
        .transport = purr_loopback_endpoint(net, (uint32_t)number + 2u),
        .server = purr_loopback_address(1),
        .sample = sample,
        .user = &who[number],
        .lead = 2,
    };
    clients[number] = purr_client_create(&desc, now);
    return clients[number];
}

// Runs everything until `until`, in frames of 11 and 22 milliseconds.
static void run(const double until)
{
    bool odd = false;
    while (now < until) {
        now += (odd = !odd) ? 0.011 : 0.022;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < 3; i++) {
            if (clients[i]) purr_client_update(clients[i], now);
        }
        purr_server_update(server, now);
    }
}

static void finish(void)
{
    for (int i = 0; i < 3; i++) purr_client_destroy(clients[i]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

static const Players *players_in(const void *world)
{
    return &((const purr_world *)world)->Players;
}

// Damage snapshot metadata in an otherwise real transfer. A short chunk must
// remain missing, and a malformed welcome must not hide the valid copy after it.
static purr_transport damaged_inner;
static purr_game damaged_game;
static uint32_t damaged_mode;
static uint32_t damaged_count;
static uint32_t damaged_unpacks;
static uint8_t damaged_pending[PURR_NET_MTU];
static uint32_t damaged_pending_size;
static purr_address damaged_pending_from;

static bool damaged_unpack(void *world, const void *base, const uint8_t *data, const uint32_t size)
{
    damaged_unpacks++;
    return purr_game_api.unpack_delta(world, base, data, size);
}

static void damaged_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    (void)self;
    damaged_inner.send(damaged_inner.self, to, data, size);
}

static uint32_t damaged_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    (void)self;
    if (damaged_pending_size) {
        const uint32_t size = damaged_pending_size;
        damaged_pending_size = 0;
        PURR_CHECK(size <= capacity);
        memcpy(data, damaged_pending, size);
        *from = damaged_pending_from;
        return size;
    }
    uint32_t size = damaged_inner.receive(damaged_inner.self, from, data, capacity);
    uint8_t *bytes = data;
    // Protocol 30: connected packets use 3-byte header (magic2, 0x80|type) + 8-byte session tag.
    // CHUNK is type 4, with uint32 number/index at 11 and 15 followed by uint16 byte count at 19.
    // WELCOME is handshake type 2 (magic2, protocol1, type1); its uint32 snapshot byte/chunk counts start at 27 and 31.
    if (damaged_mode == 1 && size >= 21u && bytes[2] == (0x80u | 4u)) {
        bytes[19] = bytes[20] = 0;
        size = 21u;
        damaged_count++;
    } else if (damaged_mode == 2 && size >= 35u && bytes[2] < 0x80u && bytes[3] == 2u) {
        purr_reader r = {bytes + 27u, 8u, 0, false};
        const uint32_t snapshot_size = purr_read_u32(&r);
        const uint32_t chunks = purr_read_u32(&r);
        if (snapshot_size) {
            memcpy(damaged_pending, data, size);
            damaged_pending_size = size;
            damaged_pending_from = *from;
            purr_writer w = {bytes + 31u, 4u, 0, false, false};
            purr_write_u32(&w, chunks + 1u);
            damaged_count++;
        }
    }
    return size;
}

static void damaged_close(void *self)
{
    (void)self;
    damaged_inner.close(damaged_inner.self);
}

static void join_damaged(const uint32_t mode)
{
    damaged_inner = purr_loopback_endpoint(net, 2);
    damaged_game = purr_game_api;
    damaged_game.pure_start = false;
    damaged_game.unpack_delta = damaged_unpack;
    damaged_mode = mode;
    damaged_count = damaged_unpacks = damaged_pending_size = 0;
    const purr_client_desc desc = {
        .game = &damaged_game,
        .transport = {.send = damaged_send, .receive = damaged_receive, .close = damaged_close},
        .server = purr_loopback_address(1), .sample = sample, .user = &who[0], .lead = 2,
    };
    clients[0] = purr_client_create(&desc, now);
}

PURR_TEST(net_short_snapshot_chunks_stay_missing)
{
    start((purr_net_conditions){0}, 13);
    join_damaged(1);
    run(0.5);
    PURR_CHECK(damaged_count > 0);
    PURR_CHECK(damaged_unpacks == 0);
    PURR_CHECK(purr_client_status_of(clients[0]).state != PURR_SESSION_CONNECTED);
    damaged_mode = 0;
    run(2.0);
    PURR_CHECK(purr_client_status_of(clients[0]).state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_client_status_of(clients[0]).resyncs == 0 && purr_client_status_of(clients[0]).world_resends == 0);
    const void *world = purr_client_verified_world(clients[0]);
    PURR_CHECK(world && players_in(world)->joined == 1);
    finish();
}

PURR_TEST(net_malformed_snapshot_counts_leave_valid_welcomes_usable)
{
    start((purr_net_conditions){0}, 17);
    join_damaged(2);
    run(2.0);
    PURR_CHECK(damaged_count > 0);
    PURR_CHECK(damaged_unpacks > 0);
    PURR_CHECK(purr_client_status_of(clients[0]).state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_client_status_of(clients[0]).resyncs == 0 && purr_client_status_of(clients[0]).world_resends == 0);
    const void *world = purr_client_verified_world(clients[0]);
    PURR_CHECK(world && players_in(world)->joined == 1);
    finish();
}

PURR_TEST(net_players_keep_the_servers_world)
{
    start((purr_net_conditions){.latency = 0.04, .jitter = 0.02, .loss = 0.1}, 12345);
    join(0);
    run(1.0);
    join(1); // Joins a match already on: gets the world, then plays on
    run(5.0);

    for (int i = 0; i < 2; i++) {
        const purr_client_status s = purr_client_status_of(clients[i]);
        PURR_CHECK(s.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(s.resyncs == 0 && s.world_resends == 0);
        PURR_CHECK(s.player.id == (uint32_t)i + 1u);
        // Close behind the server, and a little ahead of it with prediction
        PURR_CHECK(s.verified_tick + 30u > purr_server_tick(server));
        PURR_CHECK(s.predicted_tick > s.verified_tick);
        PURR_CHECK(s.predicted_tick < purr_server_tick(server) + 30u);
    }
    PURR_CHECK(players_in(purr_server_world(server))->joined == 2);

    // One leaves; the other sees it, once the network is good again. Where the network loses its goodbye, once it timed out.
    purr_client_destroy(clients[0]);
    clients[0] = NULL;
    purr_loopback_set_conditions(net, (purr_net_conditions){0});
    run(12.0);
    PURR_CHECK(players_in(purr_server_world(server))->left == 1);
    PURR_CHECK(players_in(purr_client_verified_world(clients[1]))->left == 1);
    PURR_CHECK(purr_client_status_of(clients[1]).resyncs == 0 && purr_client_status_of(clients[1]).world_resends == 0);
    finish();
}

PURR_TEST(net_a_terrible_network)
{
    start((purr_net_conditions){.latency = 0.12, .jitter = 0.08, .loss = 0.3}, 99);
    join(0);
    join(1);
    run(8.0);
    for (int i = 0; i < 2; i++) {
        const purr_client_status s = purr_client_status_of(clients[i]);
        PURR_CHECK(s.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(s.resyncs == 0 && s.world_resends == 0);
        PURR_CHECK(s.verified_tick + 60u > purr_server_tick(server));
    }
    finish();
}

// How far clients predict, and what's kept to send again, follow the tick rate.
PURR_TEST(net_other_tick_rates)
{
    static const uint32_t rates[] = {20, 240};
    for (int i = 0; i < 2; i++) {
        start_at(rates[i], (purr_net_conditions){.latency = 0.08, .jitter = 0.04, .loss = 0.1}, 11);
        join(0);
        join(1);
        run(4.0);
        for (int k = 0; k < 2; k++) {
            const purr_client_status s = purr_client_status_of(clients[k]);
            PURR_CHECK(s.state == PURR_SESSION_CONNECTED);
            PURR_CHECK(s.resyncs == 0 && s.world_resends == 0);
            PURR_CHECK(s.verified_tick + rates[i] / 2u > purr_server_tick(server)); // Within half a second
            PURR_CHECK(s.predicted_tick - s.verified_tick <= rates[i]);          // At most a second ahead
        }
        PURR_CHECK(purr_server_tick(server) + rates[i] / 10u > 4u * rates[i]);
        finish();
    }
}

PURR_TEST(net_a_client_that_diverges_gets_the_world_again)
{
    start((purr_net_conditions){.latency = 0.03}, 7);
    join(0);
    run(1.0);
    // Something went wrong on this machine: its world is no longer the server's, and
    // what it predicts from it isn't either.
    ((purr_world *)purr_client_world(clients[0]))->Players.joined = 50;
    run(3.0);
    const purr_client_status s = purr_client_status_of(clients[0]);
    PURR_CHECK(s.resyncs == 1 && s.world_resends == 0); // A tick that came out otherwise here: a resync
    PURR_CHECK(s.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(players_in(purr_client_verified_world(clients[0]))->joined == 1);
    finish();
}

// A player whose machine stopped for longer than the server keeps ticks, but
// not so long that it timed out, gets the world again and plays on.
PURR_TEST(net_a_player_far_behind_gets_the_world_again)
{
    start((purr_net_conditions){.latency = 0.03}, 21);
    join(0);
    join(1);
    run(1.0);
    purr_client *stopped = clients[1];
    clients[1] = NULL; // Not updated
    run(5.5);
    clients[1] = stopped;
    run(8.0);
    for (int i = 0; i < 2; i++) {
        const purr_client_status s = purr_client_status_of(clients[i]);
        PURR_CHECK(s.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(s.verified_tick + 30u > purr_server_tick(server));
    }
    PURR_CHECK(purr_client_status_of(clients[0]).resyncs == 0 && purr_client_status_of(clients[0]).world_resends == 0);
    // The world, once, with nothing wrong with the one it had: a resend, and no resync
    PURR_CHECK(purr_client_status_of(clients[1]).resyncs == 0 && purr_client_status_of(clients[1]).world_resends == 1);
    finish();
}

// Each world sent again is counted by why it was, whatever came before it: a world that differed, then a machine
// that stopped, then a world that differed again.
PURR_TEST(net_a_world_sent_again_is_counted_by_why_each_time)
{
    start((purr_net_conditions){.latency = 0.03}, 23);
    join(0);
    run(1.0);
    ((purr_world *)purr_client_world(clients[0]))->Players.joined = 50;
    run(3.0);
    purr_client_status s = purr_client_status_of(clients[0]);
    PURR_CHECK(s.resyncs == 1 && s.world_resends == 0);

    // Put right, it stops for longer than the server keeps ticks: that world is no resync
    purr_client *stopped = clients[0];
    clients[0] = NULL;
    run(7.5);
    clients[0] = stopped;
    run(10.0);
    s = purr_client_status_of(clients[0]);
    PURR_CHECK(s.state == PURR_SESSION_CONNECTED && s.verified_tick + 30u > purr_server_tick(server));
    PURR_CHECK(s.resyncs == 1 && s.world_resends == 1);

    // ...and a world that differs after that is one again
    ((purr_world *)purr_client_world(clients[0]))->Players.joined = 50;
    run(12.0);
    s = purr_client_status_of(clients[0]);
    PURR_CHECK(s.resyncs == 2 && s.world_resends == 1);
    PURR_CHECK(players_in(purr_client_verified_world(clients[0]))->joined == 1);
    finish();
}

// A world that came and couldn't be loaded is asked for again, as what it was asked as: the world a client gets
// for one that differed is a resync, however many transfers that took.
static purr_game unloadable_game;
static uint32_t unloadable_fails; // The loads from now that fail
static uint32_t unloadable_failed;

static bool unloadable_unpack(void *world, const void *base, const uint8_t *data, const uint32_t size)
{
    if (unloadable_fails) {
        unloadable_fails--;
        unloadable_failed++;
        return false;
    }
    return purr_game_api.unpack_delta(world, base, data, size);
}

PURR_TEST(net_a_world_that_differed_is_a_resync_though_its_first_transfer_cant_be_loaded)
{
    start((purr_net_conditions){.latency = 0.03}, 23);
    unloadable_game = purr_game_api;
    unloadable_game.unpack_delta = unloadable_unpack;
    unloadable_fails = unloadable_failed = 0;
    clients[0] = purr_client_create(&(purr_client_desc){.game = &unloadable_game,
        .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
        .sample = sample, .user = &who[0], .lead = 2}, now);
    run(1.0);
    PURR_REQUIRE(purr_client_status_of(clients[0]).state == PURR_SESSION_CONNECTED);
    ((purr_world *)purr_client_world(clients[0]))->Players.joined = 50;
    unloadable_fails = 1;
    run(4.0);
    const purr_client_status s = purr_client_status_of(clients[0]);
    PURR_CHECK(unloadable_failed == 1 && unloadable_fails == 0);
    PURR_CHECK(s.state == PURR_SESSION_CONNECTED && s.resyncs == 1 && s.world_resends == 0);
    PURR_CHECK(players_in(purr_client_verified_world(clients[0]))->joined == 1);
    finish();
}

// A game whose clients never predict (settings { prediction = Prediction.Delay; }):
// their inputs are delayed instead, so every tick runs once, as the server
// confirms it. The server runs the game as it is: the setting is the client's.
static purr_game delayed_game;

static purr_client *join_delayed(const int number)
{
    delayed_game = purr_game_api;
    delayed_game.prediction = PURR_PREDICTION_DELAY;
    const purr_client_desc desc = {
        .game = &delayed_game,
        .transport = purr_loopback_endpoint(net, (uint32_t)number + 2u),
        .server = purr_loopback_address(1),
        .sample = sample,
        .user = &who[number],
        .lead = 2,
    };
    clients[number] = purr_client_create(&desc, now);
    return clients[number];
}

PURR_TEST(net_a_client_that_never_predicts_runs_each_tick_once)
{
    start((purr_net_conditions){.latency = 0.03, .jitter = 0.01}, 23);
    join(0);
    join_delayed(1);
    run(6.0);
    const purr_client_status a = purr_client_status_of(clients[0]);
    const purr_client_status b = purr_client_status_of(clients[1]);
    PURR_CHECK(a.state == PURR_SESSION_CONNECTED && b.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(a.resyncs == 0 && a.world_resends == 0 && b.resyncs == 0 && b.world_resends == 0);
    PURR_CHECK(a.predicted_tick > a.verified_tick); // The one that predicts runs ahead
    PURR_CHECK(b.predicted_tick == b.verified_tick); // The other never past what the server confirmed
    PURR_CHECK(a.delay_ticks == 0);
    PURR_CHECK(b.delay_ticks > 0);
    // Both keep up, and both players' inputs got there: each has moved
    PURR_CHECK(a.verified_tick + 30u > purr_server_tick(server));
    PURR_CHECK(b.verified_tick + 30u > purr_server_tick(server));
    const purr_world *w = purr_server_world(server);
    PURR_CHECK(players_in(w)->joined == 2);
    uint32_t moved = 0;
    for (uint32_t row = 0; row < w->arch1_Owner_Mover.count; row++) {
        const Mover m = PURR_AT(w, arch1_Owner_Mover, Mover, row);
        moved += m.position.y != 0.0f || m.jumps > 0 ? 1u : 0u;
    }
    PURR_CHECK(moved == 2);
    // Its view blends between the last two ticks it ran, as any client's does
    const purr_view_worlds view = purr_client_view(clients[1]);
    PURR_CHECK(view.current && view.previous && view.alpha >= 0.0f && view.alpha <= 1.0f);
    finish();
}

// A made-up clock, for a client's budget: each tick costs what the test says.
static uint64_t fake_ns;
static uint64_t fake_tick_ns;

static uint64_t fake_now_ns(void)
{
    fake_ns += fake_tick_ns;
    return fake_ns;
}

PURR_TEST(net_a_client_over_its_budget_delays_its_input)
{
    start((purr_net_conditions){.latency = 0.05}, 29);
    join(0);
    // A client whose ticks cost three milliseconds each, with a budget of
    // three a frame and frames of eleven milliseconds at the shortest: one
    // rollback may take a 60th of a second, the least it ever may. With 100
    // ms round trips it predicts about eight ticks, so a wrong guess would
    // run eight again, 27 milliseconds: it delays its input until four or
    // five are left, where a rollback fits.
    fake_ns = 0;
    fake_tick_ns = 3000000;
    const purr_client_desc desc = {
        .game = &purr_game_api,
        .transport = purr_loopback_endpoint(net, 3),
        .server = purr_loopback_address(1),
        .sample = sample,
        .user = &who[1],
        .lead = 2,
        .now_ns = fake_now_ns,
        .resim_budget = 0.003,
    };
    clients[1] = purr_client_create(&desc, now);
    run(10.0);
    purr_client_status b = purr_client_status_of(clients[1]);
    printf("    with ticks of 3 ms: %u ticks of delay, %u ahead of what's confirmed; a rollback would cost %.1f ms of the %.1f it may take\n",
           b.delay_ticks, b.predicted_tick - b.verified_tick, (double)b.rollback_ms, (double)b.rollback_most_ms);
    PURR_CHECK(b.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(b.resyncs == 0 && b.world_resends == 0);
    PURR_CHECK(b.delay_ticks >= 3u);
    PURR_CHECK(b.predicted_tick - b.verified_tick <= 6u);
    PURR_CHECK(b.verified_tick + 30u > purr_server_tick(server));
    PURR_CHECK(purr_client_status_of(clients[0]).delay_ticks == 0);
    // Its ticks get cheap: it takes the delay back, a tick every half second or so
    fake_tick_ns = 1000;
    run(20.0);
    b = purr_client_status_of(clients[1]);
    PURR_CHECK(b.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(b.resyncs == 0 && b.world_resends == 0);
    PURR_CHECK(b.delay_ticks == 0);
    PURR_CHECK(b.predicted_tick > b.verified_tick + 4u);
    finish();
}

static void sample_tap(void *user, const uint32_t tick, void *input)
{
    (void)tick;
    bool *pending = user;
    *(Controls *)input = (Controls){.jump = *pending};
    *pending = false;
}

static int jumps_in(const purr_world *w)
{
    if (!w || w->arch1_Owner_Mover.count != 1) return -1;
    return PURR_AT(w, arch1_Owner_Mover, Mover, 0).jumps;
}

static void join_tapper(bool *pending)
{
    clients[0] = purr_client_create(&(purr_client_desc){
        .game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2),
        .server = purr_loopback_address(1), .sample = sample_tap, .user = pending, .lead = 2,
    }, now);
}

PURR_TEST(net_tap_first_of_three_fresh_samples)
{
    bool pending = false;
    purr_session *host = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = sample_tap, .user = &pending});
    purr_session_start(host, NULL, 0);
    for (int i = 1; i <= 30; i++) purr_session_update(host, i / 60.0);
    pending = true;
    purr_session_update(host, 33 / 60.0);
    PURR_CHECK(!pending);
    PURR_CHECK(jumps_in(purr_session_server_world(host)) == 1);
    purr_session_destroy(host);
}

static void tap_after_join(int phase, int frame, int latency_ms, int gap_step, int wait_ms)
{
    for (int extra = 0; extra <= 40; extra += gap_step) {
        bool idle = false, pending = false;
        purr_loopback *wire = purr_loopback_create(42);
        purr_loopback_set_conditions(wire, (purr_net_conditions){.latency = latency_ms / 1000.0});
        purr_session *host = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = sample_tap, .user = &idle});
        purr_session *guest = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = sample_tap, .user = &pending});
        purr_session_start(host, NULL, 0);
        purr_session_open(host, purr_loopback_endpoint(wire, 1));
        purr_session_join(guest, purr_loopback_endpoint(wire, 2), purr_loopback_address(1), 0);
        bool armed = false;
        int next = phase;
        for (int ms = 0; ms < wait_ms + 1200 + 8 * latency_ms; ms++) {
            const double time = ms / 1000.0;
            purr_loopback_set_time(wire, time);
            const bool host_frame = frame == 1 || (frame == 17 ? ms % 17 == 0
                : ms % 50 == 0 || ms % 50 == 16 || ms % 50 == 33);
            if (host_frame) purr_session_update(host, time);
            if (ms != next) continue;
            next += frame;
            purr_session_update(guest, time);
            const purr_world *view = purr_session_world(guest);
            if (!armed && ms >= wait_ms && view && view->Players.joined == 2) {
                armed = pending = true;
                next += extra;
            }
        }
        const purr_world *w = purr_session_server_world(host);
        const purr_world *view = purr_session_world(guest);
        PURR_CHECK(armed && !pending);
        PURR_CHECK(w && w->arch1_Owner_Mover.count == 2 && PURR_AT(w, arch1_Owner_Mover, Mover, 1).jumps == 1);
        PURR_CHECK(view && view->arch1_Owner_Mover.count == 2 && PURR_AT(view, arch1_Owner_Mover, Mover, 1).jumps == 1);
        PURR_CHECK(purr_session_status_of(guest).client.resyncs == 0);
        purr_session_destroy(guest);
        purr_session_destroy(host);
        purr_loopback_destroy(wire);
    }
}

typedef struct volley {
    bool pending, released;
    int sampled;
} volley;

static void volley_sample(void *user, uint32_t tick, void *input)
{
    volley *taps = user;
    taps->released = !taps->pending;
    if (taps->pending) taps->sampled++;
    sample_tap(&taps->pending, tick, input);
}

static void stall_volley(int phase, int latency_ms)
{
    bool idle = false;
    volley taps = {0};
    purr_loopback *wire = purr_loopback_create(42);
    purr_loopback_set_conditions(wire, (purr_net_conditions){.latency = latency_ms / 1000.0});
    purr_session *host = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = sample_tap, .user = &idle});
    purr_session *guest = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = volley_sample, .user = &taps});
    purr_session_start(host, NULL, 0);
    purr_session_open(host, purr_loopback_endpoint(wire, 1));
    purr_session_join(guest, purr_loopback_endpoint(wire, 2), purr_loopback_address(1), 0);
    int next = phase, presses = 0;
    // Ten predicted ticks can pass in two catch-up frames. Require a
    // release sample between taps so two held values are distinct edges.
    uint32_t ready = 150;
    for (int ms = 0; ms < 8500; ms++) {
        const double time = ms / 1000.0;
        purr_loopback_set_time(wire, time);
        if (ms % 7 == 0) purr_session_update(host, time);
        if (ms != next) continue;
        next += 7;
        purr_session_update(guest, time);
        const uint32_t tick = purr_session_status_of(guest).client.predicted_tick;
        if (!ready) ready = tick + 10;
        if (!taps.released || presses == 14 || tick < ready) continue;
        taps.pending = true;
        taps.released = false;
        next += presses < 8 ? 40 : presses < 11 ? 150 : 300;
        ready = 0;
        presses++;
    }
    const purr_world *w = purr_session_server_world(host);
    const purr_world *view = purr_session_world(guest);
    PURR_CHECK(presses == 14 && taps.sampled == 14 && taps.released);
    PURR_CHECK(w && w->arch1_Owner_Mover.count == 2 && PURR_AT(w, arch1_Owner_Mover, Mover, 1).jumps == 14);
    PURR_CHECK(view && view->arch1_Owner_Mover.count == 2 && PURR_AT(view, arch1_Owner_Mover, Mover, 1).jumps == 14);
    purr_session_destroy(guest);
    purr_session_destroy(host);
    purr_loopback_destroy(wire);
}

PURR_TEST(net_tap_after_guest_stall)
{
    for (int phase = 0; phase < 7; phase++) {
        stall_volley(phase, 1);
        stall_volley(phase, 160);
    }
}

// A host poll at resume or 1 ms later gives the guest the same last
// report. In the first case the host can already have run that tick.
PURR_TEST(net_first_tap_at_stall_boundary)
{
    for (int phase = 0; phase < 20; phase++) for (int offset = 0; offset <= 1; offset++) {
        bool idle = false;
        volley taps = {0};
        purr_loopback *wire = purr_loopback_create(42);
        purr_loopback_set_conditions(wire, (purr_net_conditions){.latency = .001});
        purr_session *host = purr_session_create(&(purr_session_desc){
            .game = &purr_game_api, .sample = sample_tap, .user = &idle, .tick_rate = 50});
        purr_session *guest = purr_session_create(&(purr_session_desc){
            .game = &purr_game_api, .sample = volley_sample, .user = &taps, .tick_rate = 50});
        purr_session_start(host, NULL, 0);
        purr_session_open(host, purr_loopback_endpoint(wire, 1));
        int next = 500 + phase, resume = 0;
        for (int ms = 0; ms < 1100; ms++) {
            const double time = ms / 1000.0;
            purr_loopback_set_time(wire, time);
            if ((ms % 3 == 0 && (!resume || ms < resume - 21 || ms > resume + 2))
                || (resume && ms == resume + offset)) purr_session_update(host, time);
            if (ms != next) continue;
            if (ms == 500 + phase)
                purr_session_join(guest, purr_loopback_endpoint(wire, 2), purr_loopback_address(1), 0);
            purr_session_update(guest, time);
            next += 3;
            const purr_world *view = purr_session_world(guest);
            if (!resume && view && view->Players.joined == 2) {
                taps.pending = true;
                next = resume = ms + 226;
            }
            if (resume && ms == resume + 21) PURR_CHECK(taps.sampled == 1);
        }
        const purr_world *w = purr_session_server_world(host);
        const purr_world *view = purr_session_world(guest);
        PURR_CHECK(taps.sampled == 1 && taps.released);
        PURR_CHECK(w && w->arch1_Owner_Mover.count == 2 && PURR_AT(w, arch1_Owner_Mover, Mover, 1).jumps == 1);
        PURR_CHECK(view && view->arch1_Owner_Mover.count == 2 && PURR_AT(view, arch1_Owner_Mover, Mover, 1).jumps == 1);
        purr_session_destroy(guest);
        purr_session_destroy(host);
        purr_loopback_destroy(wire);
    }
}

typedef struct { bool moving; int count; uint32_t first; } pause_walk;
static void walk_sample(void *user, uint32_t tick, void *input)
{
    pause_walk *p = user;
    if (p->moving) {
        if (!p->count) p->first = tick;
        p->count++;
    }
    *(Controls *)input = (Controls){.move.x = p->moving ? 1.f : 0.f};
}

PURR_TEST(net_walk_after_guest_pause)
{
    const int gaps[] = {0, 40, 170, 902};
    for (int i = 0; i < 4; i++) {
        pause_walk p = {0};
        bool idle = false;
        purr_loopback *wire = purr_loopback_create(42);
        purr_loopback_set_conditions(wire, (purr_net_conditions){.latency = .002});
        purr_session *host = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = sample_tap, .user = &idle});
        purr_session *guest = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = walk_sample, .user = &p});
        purr_session_start(host, NULL, 0);
        purr_session_open(host, purr_loopback_endpoint(wire, 1));
        purr_session_join(guest, purr_loopback_endpoint(wire, 2), purr_loopback_address(1), 0);
        // Measure confirmation of the first moving sample in simulated milliseconds.
        int verified = 0;
        for (int ms = 0; ms < 6000; ms += 2) {
            double t = ms / 1000.0;
            purr_loopback_set_time(wire, t);
            purr_session_update(host, t);
            if (ms == 3000 || ms == 4500) p.moving = true;
            if (ms >= 3000 && ms < 3000 + gaps[i]) continue;
            purr_session_update(guest, t);
            if (p.first && purr_session_status_of(guest).client.verified_tick > p.first && !verified) verified = ms - 3000;
            if (p.count >= (ms < 4500 ? 20 : 40)) p.moving = false;
        }
        const purr_world *w = purr_session_server_world(host);
        PURR_CHECK(verified >= gaps[i] && verified > 0 && verified <= gaps[i] + 100);
        PURR_CHECK(p.count == 40);
        PURR_CHECK(w && w->arch1_Owner_Mover.count == 2);
        if (w && w->arch1_Owner_Mover.count == 2) {
            // Spawn at x=2, then two 20-tick holds at 5 units/s, 60 Hz.
            const float x = PURR_AT(w, arch1_Owner_Mover, Mover, 1).position.x;
            PURR_CHECK(x > 5.33f && x < 5.34f);
        }
        PURR_CHECK(purr_session_status_of(guest).client.resyncs == 0);
        purr_session_destroy(guest);
        purr_session_destroy(host);
        purr_loopback_destroy(wire);
    }
}

PURR_TEST(net_tap_after_first_owned_view)
{
    tap_after_join(8, 17, 2, 1, 0);
    // Browser frames straddle tick boundaries. A 16 ms guest frame can
    // owe two samples when the server reports that its input was late.
    for (int phase = 0; phase < 17; phase++) tap_after_join(phase, 16, 2, 1, 0);
}

PURR_TEST(net_tap_after_delayed_join)
{
    // Fast polling can exhaust the server's echo history in one RTT.
    // Also cover uneven host frames with a 7 or 16 ms guest frame.
    for (int phase = 0; phase < 17; phase++) {
        tap_after_join(phase, 1, 180, 40, 0);
        tap_after_join(phase, 7, 180, 40, 0);
        tap_after_join(phase, 16, 180, 40, 0);
    }
}

PURR_TEST(net_tap_after_frame_pause)
{
    for (int phase = 0; phase < 17; phase++) {
        tap_after_join(phase, 1, 1, 20, 0);
        tap_after_join(phase, 8, 160, 40, 2500);
        tap_after_join(phase, 8, 2, 40, 2500);
    }
}

// Present the loopback host as a room to exercise its join clock.
static void room_send(void *self, purr_address to, const void *data, uint32_t size)
{
    purr_transport *wire = self;
    to.kind = PURR_ADDRESS_LOOPBACK;
    wire->send(wire->self, to, data, size);
}

static uint32_t room_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    purr_transport *wire = self;
    const uint32_t n = wire->receive(wire->self, from, data, capacity);
    if (n) from->kind = PURR_ADDRESS_ROOM;
    return n;
}

static void room_strike(void *user, uint32_t tick, void *input)
{
    uint32_t *first = user;
    if (!*first) *first = tick;
    // A one-tick ordinary field, like a key code copied from keyboard.down.
    *(Controls *)input = (Controls){.move = purr_f2(tick == *first + 4 ? 1.f : 0.f, 0.f)};
}

PURR_TEST(net_room_join_keeps_the_release_after_a_strike)
{
    start((purr_net_conditions){.latency = 0.16}, 42);
    purr_transport wire = purr_loopback_endpoint(net, 2);
    uint32_t first = 0;
    clients[0] = purr_client_create(&(purr_client_desc){
        .game = &purr_game_api, .server = {PURR_ADDRESS_ROOM, 1, 0},
        .transport = {.self = &wire, .send = room_send, .receive = room_receive},
        .sample = room_strike, .user = &first, .lead = 1, .lead_frame = true}, now);
    // Every fifth frame owes two ticks while the world catches up.
    for (int ms = 0; ms < 2000; ms++) {
        now = ms / 1000.0;
        purr_loopback_set_time(net, now);
        if (ms % 17 == 0) purr_server_update(server, now);
        if (ms % 20 == 0) purr_client_update(clients[0], now);
    }
    const purr_world *w = purr_server_world(server);
    PURR_CHECK(first && w->arch1_Owner_Mover.count == 1
        && PURR_AT(w, arch1_Owner_Mover, Mover, 0).position.x == 1.f + (1.f / 60.f) * 5.f);
    finish();
}

// The server never uses an input whose tick it has run. A tap in it is made again in a later one, which has it once
PURR_TEST(net_tap_whose_tick_had_run_counts_once_later)
{
    const purr_net_conditions normal = {.latency = 0.08};
    start(normal, 31);
    bool pending = false;
    join_tapper(&pending);
    run(2.0);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.68});
    pending = true;
    run(2.1);
    PURR_CHECK(!pending && jumps_in(purr_client_world(clients[0])) == 1);
    run(2.6);
    PURR_CHECK(jumps_in(purr_server_world(server)) == 0);
    purr_loopback_set_conditions(net, normal);
    run(4.6);
    PURR_CHECK(jumps_in(purr_server_world(server)) == 1);
    PURR_CHECK(jumps_in(purr_client_verified_world(clients[0])) == 1);
    PURR_CHECK(jumps_in(purr_client_world(clients[0])) == 1);
    pending = true;
    run(5.6);
    PURR_CHECK(jumps_in(purr_server_world(server)) == 2);
    PURR_CHECK(jumps_in(purr_client_verified_world(clients[0])) == 2);
    PURR_CHECK(purr_client_status_of(clients[0]).resyncs == 0);
    finish();
}

// A machine that stalls for a while (a browser's page frozen, a process
// swapped out) runs far ahead of what's confirmed for a moment once it goes
// on, on a clock that jumped meanwhile, and running that many ticks again
// would cost more than a frame: no reason for input delay, which would take
// seconds to come back once the clock is put right. Its ticks are cheap
// enough that nothing else asks for any.
PURR_TEST(net_a_stall_leaves_no_lasting_delay)
{
    start((purr_net_conditions){.latency = 0.05}, 31);
    join(0);
    fake_ns = 0;
    fake_tick_ns = 500000; // Half a millisecond a tick: the eight it's ahead by fit a frame, sixty wouldn't
    const purr_client_desc desc = {
        .game = &purr_game_api,
        .transport = purr_loopback_endpoint(net, 3),
        .server = purr_loopback_address(1),
        .sample = sample,
        .user = &who[1],
        .lead = 2,
        .now_ns = fake_now_ns,
    };
    clients[1] = purr_client_create(&desc, now);
    run(5.0);
    PURR_CHECK(purr_client_status_of(clients[1]).state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_client_status_of(clients[1]).delay_ticks == 0);
    // The stall: a second and a half passes with no update of this client, while the server and the other player go on
    purr_client *stalled = clients[1];
    clients[1] = NULL;
    run(now + 1.5);
    clients[1] = stalled;
    // Then every frame for three seconds: how far ahead it got, and the most delay it took meanwhile
    uint32_t most = 0;
    uint32_t furthest = 0;
    const double resumed = now;
    while (now < resumed + 3.0) {
        run(now + 0.005);
        const purr_client_status s = purr_client_status_of(clients[1]);
        if (s.delay_ticks > most) most = s.delay_ticks;
        if (s.predicted_tick - s.verified_tick > furthest) furthest = s.predicted_tick - s.verified_tick;
    }
    const purr_client_status b = purr_client_status_of(clients[1]);
    printf("    after a stall of 1.5 s it ran %u ticks ahead at the most, took %u ticks of delay at the most, and has %u three seconds on\n",
           furthest, most, b.delay_ticks);
    PURR_CHECK(b.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(b.resyncs == 0 && b.world_resends == 0);
    PURR_CHECK(most <= 2u);
    PURR_CHECK(b.delay_ticks == 0);
    // The network stalls instead: nothing arrives for a second and a half,
    // while this machine goes on predicting on its clock, and then it all
    // comes at once, with the ticks since to run again
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 1.5});
    run(now + 1.5);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05});
    most = 0;
    furthest = 0;
    const double arrived = now;
    while (now < arrived + 4.0) {
        run(now + 0.005);
        const purr_client_status s = purr_client_status_of(clients[1]);
        if (s.delay_ticks > most) most = s.delay_ticks;
        if (s.predicted_tick - s.verified_tick > furthest) furthest = s.predicted_tick - s.verified_tick;
    }
    const purr_client_status a = purr_client_status_of(clients[1]);
    printf("    after the network stalled for 1.5 s it ran %u ticks ahead at the most, took %u ticks of delay at the most, and has %u"
           " four seconds on\n", furthest, most, a.delay_ticks);
    PURR_CHECK(a.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(furthest >= 40u);
    PURR_CHECK(most <= 2u);
    PURR_CHECK(a.delay_ticks == 0);
    finish();
}

// What a match costs to keep going, through transports that count it: two
// players, 50 ms away, for ten seconds after joining.
static purr_transport counted_inner[3];
static uint64_t counted_bytes[3];
static uint64_t counted_proof_bytes[3];
static uint64_t counted_datagrams[3];

static void counted_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    const intptr_t i = (intptr_t)self;
    counted_bytes[i] += size;
    counted_datagrams[i]++;
    const uint8_t b2 = size >= 3u ? ((const uint8_t *)data)[2] : 0u;
    const uint8_t kind = (b2 & 0x80u) ? (uint8_t)(b2 & 0x7Fu) : (size >= 4u ? ((const uint8_t *)data)[3] : 0u);
    if (kind == 4u || kind == 5u || kind == 6u) counted_proof_bytes[i] += 8u; // Protocol 30 CHUNK/CLIENT/SERVER tag
    counted_inner[i].send(counted_inner[i].self, to, data, size);
}

static uint32_t counted_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    const intptr_t i = (intptr_t)self;
    return counted_inner[i].receive(counted_inner[i].self, from, data, capacity);
}

static void counted_close(void *self)
{
    const intptr_t i = (intptr_t)self;
    counted_inner[i].close(counted_inner[i].self);
}

static purr_transport counted(const intptr_t i, const uint32_t endpoint)
{
    counted_inner[i] = purr_loopback_endpoint(net, endpoint);
    return (purr_transport){.self = (void *)i, .send = counted_send, .receive = counted_receive, .close = counted_close};
}

PURR_TEST(net_a_match_costs_little_to_keep_going)
{
    now = 0.0;
    net = purr_loopback_create(3);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {counted(0, 1)}};
    server = purr_server_create(&desc, now);
    memset(clients, 0, sizeof clients);
    for (int i = 0; i < 2; i++) {
        const purr_client_desc client = {.game = &purr_game_api, .transport = counted(i + 1, (uint32_t)i + 2u),
                                         .server = purr_loopback_address(1), .sample = sample, .user = &who[i], .lead = 2};
        clients[i] = purr_client_create(&client, now);
    }
    run(10.0); // Past the datagrams each player's loss is first measured over: until then every tick goes in eight
    memset(counted_bytes, 0, sizeof counted_bytes);
    memset(counted_proof_bytes, 0, sizeof counted_proof_bytes);
    run(20.0);
    for (int i = 0; i < 2; i++) PURR_CHECK(purr_client_status_of(clients[i]).resyncs == 0 && purr_client_status_of(clients[i]).world_resends == 0);
    // About 3 KB a second to each player and 2.7 KB a second from each, at 60 ticks a second: each tick's hash
    // in two datagrams (it was every datagram until a round trip said it came, 7 KB a second), and from a
    // player its inputs until the server says it has them. The ceilings are of what's sent less the cookie
    // and attempt every datagram has, counted apart.
    printf("    wire bytes %llu/%llu/%llu, proof bytes %llu/%llu/%llu\n",
        (unsigned long long)counted_bytes[0], (unsigned long long)counted_bytes[1], (unsigned long long)counted_bytes[2],
        (unsigned long long)counted_proof_bytes[0], (unsigned long long)counted_proof_bytes[1],
        (unsigned long long)counted_proof_bytes[2]);
    PURR_CHECK(counted_bytes[0] - counted_proof_bytes[0] < 46000u);
    PURR_CHECK(counted_bytes[1] - counted_proof_bytes[1] < 10000u && counted_bytes[2] - counted_proof_bytes[2] < 10000u);
    finish();
}

// Protocol 30 compact wire format: verifies steady-state per-packet byte sizes
// at 170 ms RTT and exact recovery under periodic packet loss in both directions.
PURR_TEST(net_protocol30_compact_wire_and_single_drop_recovery)
{
    now = 0.0;
    net = purr_loopback_create(30);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.085});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {counted(0, 1)}};
    server = purr_server_create(&desc, now);
    memset(clients, 0, sizeof clients);
    for (int i = 0; i < 2; i++) {
        const purr_client_desc client = {.game = &purr_game_api, .transport = counted(i + 1, (uint32_t)i + 2u),
                                         .server = purr_loopback_address(1), .sample = sample, .user = &who[i], .lead = 2};
        clients[i] = purr_client_create(&client, now);
    }
    run(10.0); // Past initial loss window (FRAME_COPIES = 2 settled)
    memset(counted_bytes, 0, sizeof counted_bytes);
    memset(counted_datagrams, 0, sizeof counted_datagrams);
    run(15.0);
    PURR_REQUIRE(counted_datagrams[0] >= 500u && counted_datagrams[1] >= 250u && counted_datagrams[2] >= 250u);
    const double avg_srv = (double)counted_bytes[0] / (double)counted_datagrams[0];
    const double avg_c0 = (double)counted_bytes[1] / (double)counted_datagrams[1];
    const double avg_c1 = (double)counted_bytes[2] / (double)counted_datagrams[2];
    printf("    protocol 30 170ms RTT steady avg bytes/pkt: SERVER=%.1f, CLIENT=%.1f/%.1f\n", avg_srv, avg_c0, avg_c1);
    PURR_CHECK(avg_srv < 46.0);
    PURR_CHECK(avg_c0 < 25.0 && avg_c1 < 25.0);
    // Now add 3% packet loss + 5 ms jitter: CLIENT_PKT_INPUT_DELTA + FRAME_COPIES=2 + adaptive spare must stay synced
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.085, .jitter = 0.005, .loss = 0.03});
    run(25.0);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.085});
    run(27.0);
    for (int i = 0; i < 2; i++) {
        const purr_client_status st = purr_client_status_of(clients[i]);
        PURR_CHECK(st.state == PURR_SESSION_CONNECTED && st.resyncs == 0 && st.world_resends == 0);
    }
    finish();
}

// A server and players with no frame cap, updating 2,000 times a second where the game ticks 60, 10 ms apart: they
// send a few datagrams a tick each way, not one an update. A SERVER with no tick in it that says nothing new waits
// for a tick's time, and a player answers what changed, not every SERVER it hears. Its ping, its inputs' wait and
// their lead are what they are at 60 updates a second.
PURR_TEST(net_a_match_with_no_frame_cap_sends_a_few_datagrams_a_tick)
{
    float early_capped[2] = {0};
    for (int uncapped = 0; uncapped < 2; uncapped++) {
        now = 0.0;
        net = purr_loopback_create(3);
        purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.01});
        const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {counted(0, 1)}};
        server = purr_server_create(&desc, now);
        memset(clients, 0, sizeof clients);
        for (int i = 0; i < 2; i++) {
            const purr_client_desc client = {.game = &purr_game_api, .transport = counted(i + 1, (uint32_t)i + 2u),
                                             .server = purr_loopback_address(1), .sample = sample, .user = &who[i], .lead = 2};
            clients[i] = purr_client_create(&client, now);
        }
        const double step = uncapped ? 0.0005 : 1.0 / 60.0;
        uint32_t late[2] = {0};
        for (int phase = 0; phase < 2; phase++) {
            const double until = phase ? 8.0 : 4.0; // Joined, and its loss measured; then four seconds counted
            memset(counted_datagrams, 0, sizeof counted_datagrams);
            for (int i = 0; phase && i < 2; i++) late[i] = purr_client_status_of(clients[i]).late_ticks;
            while (now < until) {
                now += step;
                purr_loopback_set_time(net, now);
                for (int i = 0; i < 2; i++) purr_client_update(clients[i], now);
                purr_server_update(server, now);
            }
        }
        printf("    %s: datagrams from the server %llu, from the players %llu and %llu, in 240 ticks\n",
               uncapped ? "2,000 updates a second" : "60 updates a second", (unsigned long long)counted_datagrams[0],
               (unsigned long long)counted_datagrams[1], (unsigned long long)counted_datagrams[2]);
        for (int i = 0; i < 2; i++) {
            const purr_client_status s = purr_client_status_of(clients[i]);
            printf("    player %d: ping %u ms, inputs wait %.1f ms, delay %u ticks, late %u\n", i, s.ping_ms,
                   (double)s.early_ms, s.delay_ticks, s.late_ticks);
            PURR_CHECK(s.state == PURR_SESSION_CONNECTED);
            // 10 ms each way, and the updates' waits: this transport doesn't say when a datagram arrived, so they
            // are a part of the ping, which at 2,000 a second is nothing (the server's own wait never is: held_ms)
            PURR_CHECK(s.ping_ms >= 19u && s.ping_ms <= (uncapped ? 21u : 34u));
            PURR_CHECK(s.late_ticks == late[i] && s.resyncs == 0 && s.world_resends == 0); // None late while counted
            if (!uncapped) early_capped[i] = s.early_ms;
            else PURR_CHECK(s.early_ms <= early_capped[i] + 2.0f); // Its inputs no earlier than its frames make them
        }
        if (uncapped) {
            // 240 ticks of 8,000 updates (it was 8,000 each way to each player, one an update): to each player its
            // ticks, each in two datagrams, and an answer to each of its CLIENTs; from each what changed (its input,
            // the ticks it has), and once a tick at the least
            PURR_CHECK(counted_datagrams[0] <= 2u * 240u * 6u);
            PURR_CHECK(counted_datagrams[1] <= 240u * 4u && counted_datagrams[2] <= 240u * 4u);
        }
        finish();
    }
}

// A ping is the network's round trip, and counts no wait for an update: the
// transport says when a datagram arrived, which is before the update that
// read it, and the server says how long it held what it answers. Updates here
// are 11 and 22 ms apart, so an answer is read up to two of them after it
// could have been, which is what the client waits by and no part of its ping.
PURR_TEST(net_a_ping_is_the_networks_round_trip)
{
    start((purr_net_conditions){.latency = 0.04}, 7);
    join(0);
    join(1);
    run(3.0);
    for (int i = 0; i < 2; i++) {
        const purr_client_status s = purr_client_status_of(clients[i]);
        PURR_CHECK(s.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(s.ping_ms >= 79u && s.ping_ms <= 81u); // 40 ms each way
        PURR_CHECK(s.answer_ms >= s.ping_ms + 11u);       // ...and an update or two before it's read
    }
    // A network that takes no time, as between two players at one desk: a
    // ping of nothing, whatever the updates' pace
    purr_loopback_set_conditions(net, (purr_net_conditions){0});
    run(4.0);
    for (int i = 0; i < 2; i++) {
        const purr_client_status s = purr_client_status_of(clients[i]);
        PURR_CHECK(s.ping_ms == 0u);
        PURR_CHECK(s.answer_ms >= 11u);
    }
    // ...and one that jitters: the ping follows each trip, never a frame more
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.02, .jitter = 0.01});
    run(6.0);
    for (int i = 0; i < 2; i++) {
        const purr_client_status s = purr_client_status_of(clients[i]);
        PURR_CHECK(s.ping_ms >= 39u && s.ping_ms <= 61u);
        PURR_CHECK(s.resyncs == 0 && s.world_resends == 0);
    }
    finish();

    // Through a transport that can't say when datagrams arrive, they arrive
    // as they're read: the ping counts the waits, as an answer does.
    now = 0.0;
    net = purr_loopback_create(7);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.04});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {counted(0, 1)}};
    server = purr_server_create(&desc, now);
    memset(clients, 0, sizeof clients);
    const purr_client_desc client = {.game = &purr_game_api, .transport = counted(1, 2), .server = purr_loopback_address(1),
                                     .sample = sample, .user = &who[0], .lead = 2};
    clients[0] = purr_client_create(&client, now);
    run(3.0);
    const purr_client_status s = purr_client_status_of(clients[0]);
    PURR_CHECK(s.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(s.ping_ms >= 80u + 11u && s.ping_ms + 1u >= s.answer_ms && s.ping_ms <= s.answer_ms + 1u);
    finish();
}

// A player's cookie gets them their PlayerID back.
static purr_client *join_as(const int number, const uint64_t cookie)
{
    purr_client *c = join(number);
    purr_client_destroy(c);
    const purr_client_desc desc = {
        .game = &purr_game_api,
        .transport = purr_loopback_endpoint(net, (uint32_t)number + 2u),
        .server = purr_loopback_address(1),
        .sample = sample,
        .user = &who[number],
        .lead = 2,
        .cookie = cookie,
    };
    clients[number] = purr_client_create(&desc, now);
    return clients[number];
}

PURR_TEST(net_a_player_takes_over_from_a_connection_gone_quiet)
{
    start((purr_net_conditions){.latency = 0.02}, 3);
    join(0);
    run(1.0);
    const uint64_t cookie = purr_client_status_of(clients[0]).cookie;
    PURR_CHECK(cookie != 0);
    // The first connection goes quiet (its machine's address changed, say),
    // and the same player connects again before the server gives up on them.
    purr_client *quiet = clients[0];
    clients[0] = NULL;
    join_as(1, cookie);
    run(2.0);
    const purr_client_status s = purr_client_status_of(clients[1]);
    PURR_CHECK(s.state == PURR_SESSION_CONNECTED && s.player.id == 1u && s.cookie == cookie);
    const Players *players = players_in(purr_server_world(server));
    PURR_CHECK(players->joined == 1 && players->left == 0); // No events: nothing happened, as far as the game knows
    PURR_CHECK(purr_server_player_count(server) == 1);
    purr_client_destroy(quiet);
    finish();
}

PURR_TEST(net_a_player_who_left_comes_back_as_themselves)
{
    start((purr_net_conditions){.latency = 0.02}, 4);
    join(0);
    run(0.5);
    join(1);
    run(1.0);
    const uint64_t cookie = purr_client_status_of(clients[0]).cookie;
    purr_client_destroy(clients[0]);
    clients[0] = NULL;
    run(1.5);
    PURR_CHECK(players_in(purr_server_world(server))->left == 1);

    join_as(2, cookie);
    run(2.5);
    const purr_client_status back = purr_client_status_of(clients[2]);
    PURR_CHECK(back.state == PURR_SESSION_CONNECTED && back.player.id == 1u); // Player 0 again
    PURR_CHECK(players_in(purr_server_world(server))->joined == 3); // PlayerJoined again, with the same PlayerID
    PURR_CHECK(purr_client_status_of(clients[1]).player.id == 2u);

    // Without the cookie, a new player.
    join_as(0, 0);
    run(3.5);
    PURR_CHECK(purr_client_status_of(clients[0]).player.id == 3u);
    finish();
}

PURR_TEST(net_a_session_joins_the_same_server_as_the_same_player)
{
    start((purr_net_conditions){.latency = 0.01}, 5);
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample, .user = &who[0]});
    join(1); // Someone else is there first: player 0
    run(0.5);
    for (int round = 0; round < 2; round++) {
        purr_session_join(s, purr_loopback_endpoint(net, 10u + (uint32_t)round), purr_loopback_address(1), now);
        const double until = now + 1.0;
        while (now < until) {
            now += 1.0 / 60.0;
            purr_loopback_set_time(net, now);
            purr_session_update(s, now);
            purr_client_update(clients[1], now);
            purr_server_update(server, now);
        }
        PURR_CHECK(purr_session_status_of(s).client.player.id == 2u); // Player 1, both times
        purr_session_leave(s);
    }
    purr_session_destroy(s);
    finish();
}

PURR_TEST(net_the_server_turns_away_other_games)
{
    start((purr_net_conditions){0}, 1);
    purr_game other = purr_game_api;
    uint8_t other_simulation[32];
    memcpy(other_simulation, purr_game_api.simulation, 32);
    other_simulation[0] ^= 1u;
    other.simulation = other_simulation;
    const purr_client_desc desc = {.game = &other, .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1)};
    clients[0] = purr_client_create(&desc, now);
    run(0.5);
    const purr_client_status s = purr_client_status_of(clients[0]);
    PURR_CHECK(s.state == PURR_SESSION_OFFLINE && s.reason == PURR_DISCONNECT_WRONG_BUILD);
    PURR_CHECK(strstr(s.message, "Different simulation") != NULL);
    finish();
}

// Another build of the test's game, as purrc would have written its parts (purr/simulation_parts.h): the host's
// version text and digests, but where it says otherwise
typedef struct build_symbol {
    const char *name;
    uint8_t id;      // Its name's digest, the same in both builds
    uint8_t state;   // Its state's: 0 not defined, another for each value
    uint8_t flags;   // PURR_PART_*
} build_symbol;

typedef struct build_parts {
    const char *version; // NULL: the test game's
    uint8_t purr, code, assets, c, symbols; // 0: the test game's digest; another: one that isn't
    const char *packages[4];        // Each with C files: "" for the game's own
    int package_count;
    build_symbol symbol_list[16];
    int symbol_count;
    bool none; // A table with no parts (a handwritten one's)
} build_parts;

typedef struct build {
    purr_game game;
    uint8_t simulation[32];
    uint8_t parts[256];
    char names[256];
} build;

static void make_build(build *b, const build_parts *p)
{
    b->game = purr_game_api;
    memcpy(b->simulation, purr_game_api.simulation, 32);
    b->game.simulation = b->simulation;
    if (p->none) {
        b->simulation[0] ^= 1u;
        b->game.simulation_parts = NULL;
        b->game.simulation_names = NULL;
        return;
    }
    const uint8_t *real = purr_game_api.simulation_parts;
    const uint32_t real_version = real[1];
    const char *version = p->version ? p->version : (const char *)real + 2;
    const uint32_t version_size = p->version ? (uint32_t)strlen(p->version) : real_version;
    uint32_t at = 0, named = 0;
    b->parts[at++] = PURR_PARTS_LAYOUT;
    b->parts[at++] = (uint8_t)version_size;
    memcpy(b->parts + at, version, version_size);
    at += version_size;
    const uint8_t *digests = real + 2 + real_version;
    const uint8_t change[5] = {p->purr, p->code, p->assets, p->c, p->symbols};
    for (int i = 0; i < 5; i++) {
        memcpy(b->parts + at, digests + i * PURR_PARTS_DIGEST, PURR_PARTS_DIGEST);
        b->parts[at] ^= change[i];
        b->simulation[i] ^= change[i]; // A part that differs makes another identity
        at += PURR_PARTS_DIGEST;
    }
    if (p->version) b->simulation[5] ^= 1u;
    b->parts[at++] = (uint8_t)p->package_count;
    for (int i = 0; i < p->package_count; i++) {
        b->parts[at++] = (uint8_t)strlen(p->packages[i]);
        b->parts[at++] = 0xC0u;
        memcpy(b->names + named, p->packages[i], strlen(p->packages[i]) + 1u);
        named += (uint32_t)strlen(p->packages[i]) + 1u;
    }
    b->parts[at++] = (uint8_t)p->symbol_count;
    for (int i = 0; i < p->symbol_count; i++) {
        const build_symbol *y = &p->symbol_list[i];
        const uint8_t bytes[PURR_PARTS_SYMBOL] = {y->id, 0x5Au, y->state, 0xA5u, y->flags};
        memcpy(b->parts + at, bytes, sizeof bytes);
        at += PURR_PARTS_SYMBOL;
        memcpy(b->names + named, y->name, strlen(y->name) + 1u);
        named += (uint32_t)strlen(y->name) + 1u;
    }
    b->game.simulation_parts = b->parts;
    b->game.simulation_names = b->names;
}

static build host_build, joiner_build;

// The sentence a build that `joiner` describes reads when a host of `host`'s refuses it (NULL: the test game itself)
static purr_client_status refused(const build_parts *host, const build_parts *joiner)
{
    now = 0.0;
    net = purr_loopback_create(1);
    memset(clients, 0, sizeof clients);
    make_build(&host_build, host ? host : &(build_parts){0});
    server = purr_server_create(&(purr_server_desc){.game = &host_build.game, .tick_rate = 60,
                                                    .transports = {purr_loopback_endpoint(net, 1)}}, now);
    make_build(&joiner_build, joiner);
    clients[0] = purr_client_create(&(purr_client_desc){.game = &joiner_build.game, .transport = purr_loopback_endpoint(net, 2),
                                                        .server = purr_loopback_address(1)}, now);
    run(0.5);
    const purr_client_status s = purr_client_status_of(clients[0]);
    PURR_CHECK(s.state == PURR_SESSION_OFFLINE && s.reason == PURR_DISCONNECT_WRONG_BUILD);
    PURR_CHECK(strstr(s.message, "Different simulation") == s.message);
    PURR_CHECK(purr_server_refused_builds(server) == 1u);
    finish();
    return s;
}

static bool says(const purr_client_status s, const char *words)
{
    if (strcmp(s.message, words) == 0) return true;
    fprintf(stderr, "said:     %s\nexpected: %s\n", s.message, words);
    return false;
}

static const build_symbol DEBUG_defined_read = {"DEBUG", 0xDEu, 1, PURR_PART_DEFINED | PURR_PART_READ};
static const build_symbol DEBUG_read = {"DEBUG", 0xDEu, 0, PURR_PART_READ};
static const build_symbol DEBUG_defined = {"DEBUG", 0xDEu, 1, PURR_PART_DEFINED};

// The same sources' builds that still differ: most often an older copy still running at the address, so a join named
// as the player gave it says which host refused it (the trial's Godot join, a stale host on the port)
PURR_TEST(net_a_refused_join_names_the_host_that_refused_it)
{
    now = 0.0;
    net = purr_loopback_create(1);
    memset(clients, 0, sizeof clients);
    make_build(&host_build, &(build_parts){0});
    server = purr_server_create(&(purr_server_desc){.game = &host_build.game, .tick_rate = 60,
                                                    .transports = {purr_loopback_endpoint(net, 1)}}, now);
    make_build(&joiner_build, &(build_parts){.code = 1});
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &joiner_build.game});
    PURR_REQUIRE(s != NULL);
    purr_session_name_server(s, "127.0.0.1:7777");
    purr_session_join(s, purr_loopback_endpoint(net, 2), purr_loopback_address(1), now);
    purr_session_event e = {0};
    bool refused = false;
    while (now < 1.0 && !refused) {
        now += 0.011;
        purr_loopback_set_time(net, now);
        purr_session_update(s, now);
        purr_server_update(server, now);
        while (!refused && purr_session_next_event(s, &e)) refused = e.kind == PURR_SESSION_DISCONNECTED_EVENT;
    }
    PURR_CHECK(refused && e.reason == PURR_DISCONNECT_WRONG_BUILD);
    PURR_CHECK(strcmp(e.message, "Different simulation: the host's game (its simulated code, scenes or settings) is not "
                                 "this machine's. Build both from the same sources. It was the host at 127.0.0.1:7777: if "
                                 "that should be this build, close an older copy of the game still running there.") == 0);
    if (!refused || e.reason != PURR_DISCONNECT_WRONG_BUILD) fprintf(stderr, "said: %s\n", e.message);
    purr_session_destroy(s);
    finish();
}

PURR_TEST(net_a_refused_join_says_which_part_of_the_simulation_differs)
{
    const uint8_t *real = purr_game_api.simulation_parts;
    PURR_REQUIRE(real && real[0] == PURR_PARTS_LAYOUT && real[1] > 0 && real[1] <= PURR_PARTS_VERSION_MOST);
    char version[PURR_PARTS_VERSION_MOST + 1] = {0};
    memcpy(version, real + 2, real[1]);
    char words[PURR_MESSAGE_BYTES];

    // The game's code: a script edited and the player not built again
    PURR_CHECK(says(refused(NULL, &(build_parts){.code = 1}),
                    "Different simulation: the host's game (its simulated code, scenes or settings) is not this machine's. "
                    "Build both from the same sources."));
    // An asset the simulation reads, the code the same: a mesh the editor exported again, a file of the game's edited
    PURR_CHECK(says(refused(NULL, &(build_parts){.assets = 1}),
                    "Different simulation: an asset the host's simulation reads (a file of the game's, or a mesh or terrain "
                    "its colliders have) is not this machine's. Build both from the same sources."));
    // ...and with the code edited too, it's the code
    PURR_CHECK(says(refused(NULL, &(build_parts){.code = 1, .assets = 1}),
                    "Different simulation: the host's game (its simulated code, scenes or settings) is not this machine's. "
                    "Build both from the same sources."));
    // purr: another version, and another build of this one, first whatever else differs
    snprintf(words, sizeof words, "Different simulation: the host runs purr %s and this machine 0.3.9. Build both "
                                  "with the same purr.", version);
    PURR_CHECK(says(refused(NULL, &(build_parts){.version = "0.3.9", .purr = 1, .code = 1, .c = 1}), words));
    snprintf(words, sizeof words, "Different simulation: the host's purr and this machine's are different builds of "
                                  "%s. Build both with the same purr.", version);
    PURR_CHECK(says(refused(NULL, &(build_parts){.purr = 1, .code = 1}), words));
    // A C file: the package it's of, or the game's own
    PURR_CHECK(says(refused(NULL, &(build_parts){.c = 1, .packages = {"box3d"}, .package_count = 1}),
                    "Different simulation: the C files of package box3d differ from the host's. Build both from the same sources."));
    PURR_CHECK(says(refused(NULL, &(build_parts){.c = 1, .packages = {""}, .package_count = 1}),
                    "Different simulation: the game's own C files differ from the host's. Build both from the same sources."));
    PURR_CHECK(says(refused(&(build_parts){.c = 2, .packages = {"steam"}, .package_count = 1}, &(build_parts){.c = 1}),
                    "Different simulation: the host's build has C files this machine's doesn't. Build both from the same sources."));
    // --define symbols, where they count for C: this machine's named, the host's counted
    const build_symbol steam = {"STEAM", 0x57u, 1, PURR_PART_DEFINED | PURR_PART_COUNTS};
    const build_symbol side = {"ARMY_SIDE", 0x51u, 3, PURR_PART_DEFINED | PURR_PART_COUNTS};
    PURR_CHECK(says(refused(NULL, &(build_parts){.symbols = 1, .symbol_list = {steam}, .symbol_count = 1}),
                    "Different simulation: the builds were given different --define symbols (here: STEAM). "
                    "Build both with the same --define symbols."));
    PURR_CHECK(says(refused(&(build_parts){.symbols = 2, .symbol_list = {steam, {"ARMY_SIDE", 0x51u, 4, side.flags}}, .symbol_count = 2},
                            &(build_parts){.symbols = 1, .symbol_list = {side}, .symbol_count = 1}),
                    "Different simulation: the builds were given different --define symbols (the host: 1 this machine's "
                    "build doesn't have; another value on the host: ARMY_SIDE). Build both with the same --define symbols."));
    // A symbol the game's code reads: the editor hosts a debug build, a --release player joins
    PURR_CHECK(says(refused(&(build_parts){.code = 2, .symbol_list = {DEBUG_defined_read}, .symbol_count = 1},
                            &(build_parts){.code = 1, .symbol_list = {DEBUG_read}, .symbol_count = 1}),
                    "Different simulation: the game's code reads DEBUG, which the host's build defines and this machine's "
                    "doesn't (a debug build there and a --release one here). Build both the same way, or keep DEBUG out of "
                    "simulated code."));
    // ...and the other way round, the host's code reading it where this one's doesn't any more
    PURR_CHECK(says(refused(&(build_parts){.code = 2, .symbol_list = {DEBUG_read}, .symbol_count = 1},
                            &(build_parts){.code = 1, .symbol_list = {DEBUG_defined}, .symbol_count = 1}),
                    "Different simulation: the game's code reads DEBUG, which this machine's build defines and the host's "
                    "doesn't (a debug build here and a --release one there). Build both the same way, or keep DEBUG out of "
                    "simulated code."));
    // A game with `dev` code: the editor, a development build, and a release player, either way round
    const build_symbol development = {PURR_PART_DEVELOPMENT, 0x44u, 1, PURR_PART_DEFINED | PURR_PART_READ};
    const build_symbol released = {PURR_PART_DEVELOPMENT, 0x44u, 2, PURR_PART_READ};
    PURR_CHECK(says(refused(&(build_parts){.code = 2, .symbol_list = {development}, .symbol_count = 1},
                            &(build_parts){.code = 1, .symbol_list = {released}, .symbol_count = 1}),
                    "Different simulation: the host runs a development build and this machine a release build, and the game "
                    "has code only a development build has. Build both the same way (Unity's editor always plays a "
                    "development build)."));
    PURR_CHECK(says(refused(&(build_parts){.code = 2, .symbol_list = {released}, .symbol_count = 1},
                            &(build_parts){.code = 1, .symbol_list = {development}, .symbol_count = 1}),
                    "Different simulation: this machine runs a development build and the host a release build, and the game "
                    "has code only a development build has. Build both the same way (Unity's editor always plays a "
                    "development build)."));
    // A debug build and a --release one whose code reads no DEBUG, the code edited: it's the code
    PURR_CHECK(says(refused(&(build_parts){.code = 2, .symbol_list = {DEBUG_defined}, .symbol_count = 1},
                            &(build_parts){.code = 1}),
                    "Different simulation: the host's game (its simulated code, scenes or settings) is not this machine's. "
                    "Build both from the same sources."));
    // A table with no parts, on either side
    const char *plain = "Different simulation: the host's build of the game is not this machine's. Build both from "
                        "the same sources with the same purr.";
    PURR_CHECK(says(refused(NULL, &(build_parts){.none = true}), plain));
    PURR_CHECK(says(refused(&(build_parts){.none = true}, &(build_parts){.code = 1}), plain));
}

// A refusal is never longer than the HELLO it answers: a host whose lists don't fit sends what fits and says the rest
// was left out, and a joiner names nothing it can't tell from what came
PURR_TEST(net_a_refusal_is_no_longer_than_the_hello_and_cuts_its_lists)
{
    build_parts many = {.symbols = 2, .symbol_count = 16};
    for (int i = 0; i < 16; i++) many.symbol_list[i] = (build_symbol){"MANY", (uint8_t)(0x10u + i), 1, PURR_PART_DEFINED | PURR_PART_COUNTS};
    make_build(&host_build, &many);
    uint8_t out[64];
    const uint32_t fixed = 2u + purr_game_api.simulation_parts[1] + PURR_PARTS_DIGEST;
    const uint32_t lists = fixed + 4u * PURR_PARTS_DIGEST + 2u;
    // Room for two of the four symbols
    const uint32_t size = purr_simulation_parts_write(&host_build.game, out, lists + 2u * PURR_PARTS_SYMBOL + 1u, false);
    PURR_CHECK(size == lists + 2u * PURR_PARTS_SYMBOL);
    PURR_CHECK(out[lists - 1u] == (2u | PURR_PARTS_CUT));
    PURR_CHECK(purr_simulation_parts_write(&host_build.game, out, fixed, false) == fixed);
    PURR_CHECK(purr_simulation_parts_write(&host_build.game, out, fixed - 1u, false) == 0u);
    PURR_CHECK(purr_simulation_parts_write(&host_build.game, out, sizeof out, true) == fixed);
    // The joiner's STEAM might be among those left out: it isn't named
    make_build(&joiner_build, &(build_parts){.symbols = 1, .symbol_list = {{"STEAM", 0x57u, 1, PURR_PART_DEFINED | PURR_PART_COUNTS}},
                                             .symbol_count = 1});
    char words[PURR_MESSAGE_BYTES];
    purr_simulation_difference(&joiner_build.game, out, size, words);
    PURR_CHECK(strstr(words, "STEAM") == NULL && strstr(words, "different --define symbols") != NULL);

    // On the wire: a HELLO of this protocol, a client's, answered by a host whose symbols don't all fit
    start((purr_net_conditions){0}, 1);
    purr_server_destroy(server);
    server = purr_server_create(&(purr_server_desc){.game = &host_build.game, .tick_rate = 60,
                                                    .transports = {purr_loopback_endpoint(net, 1)}}, now);
    purr_transport raw = purr_loopback_endpoint(net, 7);
    clients[0] = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2),
                                                        .server = purr_loopback_address(7)}, now);
    run(0.05);
    uint8_t hello[PURR_NET_MTU];
    purr_address from;
    const uint32_t hello_size = raw.receive(raw.self, &from, hello, sizeof hello);
    PURR_REQUIRE(hello_size >= 48u);
    raw.send(raw.self, purr_loopback_address(1), hello, hello_size);
    run(0.1);
    uint8_t answer[PURR_NET_MTU];
    const uint32_t got = raw.receive(raw.self, &from, answer, sizeof answer);
    PURR_CHECK(got > 9u + lists && got <= hello_size);
    PURR_CHECK(answer[3] == 3u && answer[8] == 1u && memcmp(answer + 4, hello + 44, 4) == 0);
    PURR_CHECK(answer[9 + lists - 1u] & PURR_PARTS_CUT);
    raw.close(raw.self);
    finish();
}

// Two builds of protocols that differ: the HELLO's first 48 bytes and a refusal's first 9 are where they are in every
// protocol from 29 on, so a server answers a HELLO of another protocol, and a client reads its refusal, with purr's
// part alone (FIXED_* in engine/src/session.c)
PURR_TEST(net_a_join_across_protocols_is_refused_with_both_purrs)
{
    start((purr_net_conditions){0}, 1);
    purr_transport raw = purr_loopback_endpoint(net, 7);
    // The fixed part of a HELLO of protocol 28, and nothing after it
    uint8_t hello[48] = {0};
    purr_writer w = {hello, sizeof hello, 0, false, false};
    purr_write_u16(&w, 0x5449u);
    purr_write_u8(&w, 28u);
    purr_write_u8(&w, 1u);
    purr_write_u64(&w, purr_game_api.hash);
    purr_write_bytes(&w, purr_game_api.simulation, 32);
    purr_write_u32(&w, 0xC0FFEEu);
    PURR_REQUIRE(!w.overflow && w.size == sizeof hello);
    for (int i = 0; i < 3; i++) raw.send(raw.self, purr_loopback_address(1), hello, sizeof hello); // Sent again, counted once
    raw.send(raw.self, purr_loopback_address(1), hello, sizeof hello - 1u); // Short of the fixed part: no answer
    run(0.1);
    uint8_t answer[PURR_NET_MTU];
    purr_address from;
    const uint8_t *real = purr_game_api.simulation_parts;
    const uint32_t fixed = 2u + real[1] + PURR_PARTS_DIGEST;
    for (int i = 0; i < 3; i++) {
        const uint32_t got = raw.receive(raw.self, &from, answer, sizeof answer);
        PURR_CHECK(got == 9u + fixed && got <= sizeof hello);
        PURR_CHECK(answer[0] == 0x49u && answer[1] == 0x54u && answer[2] != 28u && answer[3] == 3u);
        PURR_CHECK(answer[4] == 0xEEu && answer[5] == 0xFFu && answer[6] == 0xC0u && answer[7] == 0u && answer[8] == 1u);
        PURR_CHECK(memcmp(answer + 9, real, fixed) == 0); // The layout byte, the version and purr's digest alone
    }
    PURR_CHECK(raw.receive(raw.self, &from, answer, sizeof answer) == 0u);
    PURR_CHECK(purr_server_refused_builds(server) == 1u);
    raw.close(raw.self);

    // A client of this protocol, refused by a server of another: it reads the sentence by its nonce alone
    purr_transport host = purr_loopback_endpoint(net, 8);
    clients[0] = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2),
                                                        .server = purr_loopback_address(8)}, now);
    run(now + 0.05);
    uint8_t heard[PURR_NET_MTU];
    const uint32_t heard_size = host.receive(host.self, &from, heard, sizeof heard);
    PURR_REQUIRE(heard_size >= 48u);
    uint8_t refusal[64];
    const uint8_t other_purr[] = {1, 5, '0', '.', '1', '.', '0', 9, 9, 9, 9};
    for (int kind = 0; kind < 3; kind++) {
        purr_writer r = {refusal, sizeof refusal, 0, false, false};
        purr_write_u16(&r, 0x5449u);
        purr_write_u8(&r, 7u); // A protocol this build never spoke
        purr_write_u8(&r, 3u);
        purr_write_bytes(&r, heard + 44, 4);
        if (kind == 0) refusal[4] ^= 1u; // Another nonce: not this client's
        purr_write_u8(&r, kind == 1 ? 2u : 1u); // Full, from another protocol: not read
        purr_write_bytes(&r, other_purr, sizeof other_purr);
        host.send(host.self, from, refusal, r.size);
        run(now + 0.05);
        PURR_CHECK((purr_client_status_of(clients[0]).state == PURR_SESSION_OFFLINE) == (kind == 2));
    }
    char words[PURR_MESSAGE_BYTES];
    snprintf(words, sizeof words, "Different simulation: the host runs purr 0.1.0 and this machine %.*s. Build both "
                                  "with the same purr.",
             (int)real[1], (const char *)real + 2);
    const purr_client_status s = purr_client_status_of(clients[0]);
    PURR_CHECK(s.reason == PURR_DISCONNECT_WRONG_BUILD);
    PURR_CHECK(says(s, words));
    host.close(host.self);
    finish();
}

PURR_TEST(net_equal_simulation_can_join_despite_a_different_local_layout_identity)
{
    start((purr_net_conditions){0}, 1);
    purr_game other = purr_game_api;
    other.hash ^= 1u;
    const purr_client_desc desc = {.game = &other, .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1)};
    clients[0] = purr_client_create(&desc, now);
    run(0.5);
    PURR_CHECK(purr_client_status_of(clients[0]).state == PURR_SESSION_CONNECTED);
    finish();
}

PURR_TEST(net_recovery_restores_reconnect_cookie_metadata_outside_world_bytes)
{
    start((purr_net_conditions){0}, 1);
    join(0);
    run(0.5);
    const purr_client_status before = purr_client_status_of(clients[0]);
    PURR_REQUIRE(before.state == PURR_SESSION_CONNECTED);
    uint64_t digests[PURR_GAME_PLAYERS];
    uint8_t identities[PURR_GAME_PLAYERS][32];
    purr_server_recovery recovery = {.digests = digests, .identities = identities};
    purr_server_recovery_state(server, &recovery);
    PURR_CHECK(purr_players_has(&recovery.players, before.player.id - 1u));
    PURR_CHECK(recovery.digests[before.player.id - 1u] != 0);
    purr_world saved = {0};
    purr_world_copy(&saved, purr_server_world(server));
    const int32_t joined = saved.Players.joined;
    purr_client_destroy(clients[0]); clients[0] = NULL;
    purr_server_destroy(server);
    const purr_server_desc restored = {.game = &purr_game_api, .world = &saved, .players = recovery.players,
        .leaving = recovery.leaving, .digests = recovery.digests, .closed = true,
        .identities = (const uint8_t (*)[32])recovery.identities, .tick_rate = recovery.tick_rate, .dt = recovery.dt,
        .transports = {purr_loopback_endpoint(net, 1)}};
    server = purr_server_create(&restored, now);
    purr_world_free(&saved);
    const purr_client_desc reconnect = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2),
        .server = purr_loopback_address(1), .cookie = before.cookie, .sample = sample, .user = &who[0], .lead = 2};
    clients[0] = purr_client_create(&reconnect, now);
    run(1.0);
    const purr_client_status after = purr_client_status_of(clients[0]);
    PURR_CHECK(after.state == PURR_SESSION_CONNECTED && after.player.id == before.player.id);
    PURR_CHECK(((const purr_world *)purr_server_world(server))->Players.joined == joined);
    finish();
}

PURR_TEST(net_players_hear_when_the_server_leaves)
{
    start((purr_net_conditions){.latency = 0.02}, 1);
    join(0);
    run(1.0);
    purr_server_destroy(server);
    server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60}, now); // One with no network
    run(1.5);
    const purr_client_status s = purr_client_status_of(clients[0]);
    PURR_CHECK(s.state == PURR_SESSION_OFFLINE && s.reason == PURR_DISCONNECT_SERVER_LEFT);
    finish();
}

PURR_TEST(net_nobody_answers)
{
    start((purr_net_conditions){0}, 1);
    const purr_client_desc desc = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2),
                                   .server = purr_loopback_address(9)};
    clients[0] = purr_client_create(&desc, now);
    run(6.0);
    const purr_client_status s = purr_client_status_of(clients[0]);
    PURR_CHECK(s.state == PURR_SESSION_OFFLINE && s.reason == PURR_DISCONNECT_TIMED_OUT);
    finish();
}

// ---------------------------------------------------------------------------
// A session: this machine's own server and player, as a host program runs it.

static purr_local local;
static purr_views views;

static void session_sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    sample(&who[0], tick, input);
}

PURR_TEST(net_local_code_starts_a_match)
{
    purr_local_init(&local);
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = session_sample});
    double t = 0.0;
    purr_devices devices = {0};

    // A view asks for a match in Arena.
    local.Menu.play = true;
    purr_views_begin(&views, &devices);
    purr_frame(NULL, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    purr_session_request request;
    purr_start start;
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_START);
    PURR_CHECK(start.scene == 0 && start.value.Arena.size == 3);
    PURR_CHECK(!purr_local_take_request(&local, &request, &start));

    purr_session_start(s, &start, t);
    bool connected = false;
    for (int frame = 0; frame < 120; frame++) {
        t += 1.0 / 60.0;
        purr_session_update(s, t);
        purr_session_event e;
        while (purr_session_next_event(s, &e)) connected |= e.kind == PURR_SESSION_CONNECTED_EVENT;
    }
    PURR_CHECK(connected);
    const purr_session_status status = purr_session_status_of(s);
    PURR_CHECK(status.server && status.client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(!status.open); // No one else joins until it's opened
    PURR_CHECK(status.client.player.id == 1u);
    // On one machine the server ticks right after this player's input: nothing to predict
    PURR_CHECK(status.client.predicted_tick == status.client.verified_tick);
    PURR_CHECK(status.client.verified_tick > 100u);
    const purr_world *w = purr_session_world(s);
    PURR_REQUIRE(w != NULL);
    PURR_CHECK(w->Players.joined == 1);
    PURR_CHECK(same(w, purr_session_server_world(s)));

    // The match started in Arena, not Main.
    uint32_t arenas = 0;
    uint32_t mains = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        arenas += purr_has_Arena(w, e);
        mains += purr_has_Main(w, e);
    }
    PURR_CHECK(arenas == 1 && mains == 0);

    purr_session_leave(s);
    purr_session_event e;
    PURR_REQUIRE(purr_session_next_event(s, &e));
    PURR_CHECK(e.kind == PURR_SESSION_DISCONNECTED_EVENT && e.reason == PURR_DISCONNECT_LEFT);
    PURR_CHECK(purr_session_world(s) == NULL);
    purr_session_destroy(s);
}

// Whether the local text `t` is `expected`.
static bool shows(const purr_text t, const char *expected)
{
    const purr_str s = purr_text_read(&local.heap, t);
    return s.bytes == (int32_t)strlen(expected) && memcmp(s.ptr, expected, (size_t)s.bytes) == 0;
}

static void run_views(void)
{
    purr_devices devices = {0};
    purr_views_begin(&views, &devices);
    purr_frame(NULL, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
}

// Session.Join takes a room's code, Session.Connect an address, Session.Open
// a port, and local code reads the room the match is in from Session.room.
PURR_TEST(net_local_code_joins_rooms_and_connects_to_addresses)
{
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, (purr_player_id){1}, 20, true, true, "K7QF2M");
    run_views();
    PURR_CHECK(local.Menu.inRoom && local.Menu.roomLength == 6);
    PURR_CHECK(shows(local.Menu.shown, "Session { state = Connected, player = PlayerID(0), ping = 20, server = true, "
                                       "open = true, room = \"K7QF2M\" }"));
    // Session.invite is the room's code where there's no page to link to...
    PURR_CHECK(shows(local.Menu.invite, "K7QF2M"));
    // ...and what the host says after: a page's link
    purr_local_set_invite(&local, "https://example.com/game/?join=K7QF2M");
    run_views();
    PURR_CHECK(shows(local.Menu.invite, "https://example.com/game/?join=K7QF2M") && local.Menu.inRoom);
    // Only a whole link is one: too long for Clipboard.Copy, or with bytes that aren't printable ASCII, is none
    char long_link[300];
    memset(long_link, 'a', sizeof long_link - 1u);
    long_link[sizeof long_link - 1u] = '\0';
    purr_local_set_invite(&local, long_link);
    run_views();
    PURR_CHECK(shows(local.Menu.invite, ""));
    long_link[255] = '\0';
    purr_local_set_invite(&local, long_link);
    run_views();
    PURR_CHECK(shows(local.Menu.invite, long_link));
    purr_local_set_invite(&local, "https://example.com/\n?join=K7QF2M");
    run_views();
    PURR_CHECK(shows(local.Menu.invite, ""));
    purr_local_set_invite(&local, NULL);
    run_views();
    PURR_CHECK(shows(local.Menu.invite, ""));
    // Session.region is what the host says, "" until then and once it says so again, however long the one before was
    PURR_CHECK(shows(local.Menu.region, ""));
    purr_local_set_region(&local, "netherlands");
    run_views();
    PURR_CHECK(shows(local.Menu.region, "netherlands"));
    purr_local_set_region(&local, "ohio");
    run_views();
    PURR_CHECK(shows(local.Menu.region, "ohio"));
    purr_local_set_region(&local, long_link); // Cut to what it holds
    run_views();
    PURR_CHECK(purr_text_read(&local.heap, local.Menu.region).bytes == 63);
    purr_local_set_region(&local, NULL);
    purr_local_set_session(&local, PURR_SESSION_OFFLINE, (purr_player_id){0}, 0, false, false, "");
    run_views();
    PURR_CHECK(!local.Menu.inRoom && local.Menu.roomLength == 0 && shows(local.Menu.invite, "") && shows(local.Menu.region, ""));
    PURR_CHECK(shows(local.Menu.shown, "Session { state = Offline, player = PlayerID(none), ping = 0, server = false, "
                                       "open = false, room = \"\" }"));

    purr_session_request request;
    purr_start start;
    local.Menu.join = true;
    run_views();
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_JOIN && strcmp(request.text, "k7qf2m") == 0);

    local.Menu.connect = true;
    run_views();
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_CONNECT && strcmp(request.text, "192.168.1.5") == 0);
    PURR_CHECK(request.port == 7000u);

    // Start, then Open, in one frame: the host takes them in that order. The
    // Open before Start was for the match Start leaves.
    local.Menu.host = true;
    run_views();
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_START && start.value.Arena.size == 4);
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_OPEN && request.port == 7000u && !request.text[0]);
    PURR_CHECK(!purr_local_take_request(&local, &request, &start));

    local.Menu.own = true;
    run_views();
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_OPEN && request.port == PURR_PORT_UNSAID && strcmp(request.text, "FRXDAY") == 0);
    PURR_CHECK(!purr_local_take_request(&local, &request, &start));

    local.Menu.close = true;
    run_views();
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_CLOSE);
    PURR_CHECK(!purr_local_take_request(&local, &request, &start));

    // Kicks, in order, with their messages.
    local.Menu.kick = true;
    run_views();
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_KICK && request.player.id == 2u && strcmp(request.text, "Be nice") == 0);
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_KICK_ALL && request.text[0] == 0);
    PURR_CHECK(!purr_local_take_request(&local, &request, &start));

    // Bans and unbans go in the same queue, in order.
    local.Menu.ban = true;
    run_views();
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_BAN && request.player.id == 3u && strcmp(request.text, "Cheating") == 0);
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_BAN && request.player.id == 4u && request.text[0] == 0);
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_UNBAN && request.player.id == 4u);
    PURR_CHECK(!purr_local_take_request(&local, &request, &start));

    // Application.Quit: once, after everything else the frame asked.
    local.Menu.quit = true;
    run_views();
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_CLOSE);
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_QUIT);
    PURR_CHECK(!purr_local_take_request(&local, &request, &start));

    // Clipboard.Copy: the frame's last, after the session's requests.
    local.Menu.copy = true;
    local.Menu.close = true;
    run_views();
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_CLOSE);
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_COPY && strcmp(request.text, "room 0 \xC3\xA9") == 0);
    PURR_CHECK(!purr_local_take_request(&local, &request, &start));

    // Disconnected has a kick's message.
    purr_local_disconnected(&local, PURR_DISCONNECT_KICKED, "Be nice");
    run_views();
    PURR_CHECK(shows(local.Menu.gone, "Disconnected { reason = Kicked, message = \"Be nice\" }"));
    PURR_CHECK(shows(local.Menu.why, "Be nice"));
    purr_local_disconnected(&local, PURR_DISCONNECT_BANNED, "Cheating");
    run_views();
    PURR_CHECK(shows(local.Menu.gone, "Disconnected { reason = Banned, message = \"Cheating\" }"));
    purr_local_disconnected(&local, PURR_DISCONNECT_LEFT, NULL);
    run_views();
    PURR_CHECK(shows(local.Menu.gone, "Disconnected { reason = Left, message = \"\" }"));
}

// This machine stops for a while (a browser tab in the background, a
// breakpoint), and its server with it: for the match, that time didn't pass.
PURR_TEST(net_a_session_survives_a_pause)
{
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = session_sample});
    double t = 0.0;
    purr_session_start(s, NULL, t);
    for (int frame = 0; frame < 60; frame++) {
        t += 1.0 / 60.0;
        purr_session_update(s, t);
    }
    purr_session_event e;
    while (purr_session_next_event(s, &e)) {}
    const purr_session_status before = purr_session_status_of(s);
    PURR_REQUIRE(before.client.state == PURR_SESSION_CONNECTED);

    t += 10.0; // Twice the timeout
    for (int frame = 0; frame < 60; frame++) {
        t += 1.0 / 60.0;
        purr_session_update(s, t);
        const purr_session_status status = purr_session_status_of(s);
        PURR_CHECK(status.client.predicted_tick == status.client.verified_tick); // Nothing to catch up
    }
    bool disconnected = false;
    while (purr_session_next_event(s, &e)) disconnected |= e.kind == PURR_SESSION_DISCONNECTED_EVENT;
    PURR_CHECK(!disconnected);
    const purr_session_status after = purr_session_status_of(s);
    PURR_CHECK(after.client.state == PURR_SESSION_CONNECTED);
    // A second of play, and at most one update's ticks for the pause
    const uint32_t ticks = after.client.verified_tick - before.client.verified_tick;
    PURR_CHECK(ticks >= 60u && ticks <= 68u);
    PURR_REQUIRE(purr_session_world(s) != NULL);
    PURR_CHECK(same(purr_session_world(s), purr_session_server_world(s)));
    purr_session_destroy(s);
}

// A host whose window nobody sees updates its session only when the match is
// due its next tick (purr_session_until_tick): each update runs one, at any
// rate, though hosts add up their time in floats.
PURR_TEST(net_a_session_says_when_it_next_ticks)
{
    static const uint32_t rates[] = {1, 30, 60, 144, 1000};
    for (size_t i = 0; i < sizeof rates / sizeof rates[0]; i++) {
        purr_session *s = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = rates[i], .sample = session_sample});
        const double tick = 1.0 / (double)rates[i];
        PURR_CHECK(purr_session_until_tick(s) == tick); // No match yet: a tick at the rate one would start at
        double t = 1000.0;
        purr_session_start(s, NULL, t);
        for (int frame = 0; frame < 10 && purr_session_status_of(s).client.state != PURR_SESSION_CONNECTED; frame++) {
            t += (double)(float)purr_session_until_tick(s);
            purr_session_update(s, t);
        }
        PURR_REQUIRE(purr_session_status_of(s).client.state == PURR_SESSION_CONNECTED);
        int32_t last = ((const purr_world *)purr_session_server_world(s))->Time.tick;
        bool every_one = true;
        for (int frame = 0; frame < 200; frame++) {
            const double until = purr_session_until_tick(s);
            PURR_CHECK(until > 0.0 && until <= tick * (1.0 + 1e-6)); // A hair over when floats landed a hair before
            t += (double)(float)until; // A frame's seconds, as the platform gives them
            purr_session_update(s, t);
            const int32_t ticked = ((const purr_world *)purr_session_server_world(s))->Time.tick;
            every_one &= ticked == last + 1;
            last = ticked;
        }
        PURR_CHECK(every_one);
        PURR_CHECK(purr_session_status_of(s).client.verified_tick == (uint32_t)last);
        purr_session_destroy(s);
    }

    // A player in another machine's match goes by its own clock, at the
    // match's rate rather than its own desc's, and keeps up updating once a tick.
    start_at(30, (purr_net_conditions){.latency = 0.03, .jitter = 0.01}, 5);
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = session_sample});
    purr_session_join(s, purr_loopback_endpoint(net, 2), purr_loopback_address(1), now);
    double session_at = now;
    double server_at = now;
    uint32_t updates = 0;
    uint32_t predicted = 0;
    while (now < 4.0) {
        now = session_at < server_at ? session_at : server_at;
        purr_loopback_set_time(net, now);
        if (now == server_at) {
            purr_server_update(server, now);
            server_at += 0.016;
        }
        if (now == session_at) {
            purr_session_update(s, now);
            session_at = now + (double)(float)purr_session_until_tick(s);
            if (now >= 2.0 && !updates++) predicted = purr_session_status_of(s).client.predicted_tick;
        }
    }
    const purr_client_status status = purr_session_status_of(s).client;
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.resyncs == 0 && status.world_resends == 0);
    PURR_CHECK(updates >= 57u && updates <= 63u); // Two seconds at 30 ticks a second
    PURR_CHECK(status.predicted_tick - predicted >= 56u && status.predicted_tick - predicted <= 64u);
    PURR_CHECK(status.predicted_tick > purr_server_tick(server)); // Ahead of the server
    purr_session_destroy(s);
    finish();
}

// Played alone, the match isn't ticked twice: this machine's client runs each
// tick as its prediction, and the server takes it from there, the world the
// same as the server would have made it, frame after frame, as the input
// changes (sample's moves and jumps).
static int alone_ticks;

static void alone_tick(void *w, const purr_jobs *jobs)
{
    alone_ticks++;
    purr_game_api.tick(w, jobs);
}

PURR_TEST(net_a_session_played_alone_ticks_once)
{
    purr_game counted = purr_game_api;
    counted.tick = alone_tick;
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &counted, .tick_rate = 60, .sample = session_sample});
    double t = 0.0;
    purr_session_start(s, NULL, t);
    for (int frame = 0; frame < 30; frame++) {
        t += 1.0 / 60.0;
        purr_session_update(s, t);
    }
    const purr_session_status before = purr_session_status_of(s);
    PURR_REQUIRE(before.client.state == PURR_SESSION_CONNECTED);
    alone_ticks = 0;
    bool alike = true;
    for (int frame = 0; frame < 240; frame++) {
        t += 1.0 / 60.0;
        purr_session_update(s, t);
        alike &= same(purr_session_world(s), purr_session_server_world(s));
    }
    const purr_session_status after = purr_session_status_of(s);
    PURR_CHECK(after.client.state == PURR_SESSION_CONNECTED && after.client.resyncs == 0 && after.client.world_resends == 0);
    const int confirmed = (int)(after.client.verified_tick - before.client.verified_tick);
    PURR_CHECK(confirmed >= 235);
    PURR_CHECK(alone_ticks >= confirmed && alone_ticks < confirmed + 10);
    PURR_CHECK(alike);
    purr_session_destroy(s);
}

// ...and with another machine's player in the match too, on a network that
// delays and loses datagrams: the host's player has no world of its own, it
// shares the server's after each tick, so the match is still ticked once on
// the host's machine. The other machine predicts and is corrected as ever,
// and both players' inputs reach the match.
PURR_TEST(net_a_host_with_another_player_ticks_once)
{
    purr_game counted = purr_game_api;
    counted.tick = alone_tick;
    purr_loopback *lossy = purr_loopback_create(2);
    purr_loopback_set_conditions(lossy, (purr_net_conditions){.latency = 0.03, .jitter = 0.01, .loss = 0.05});
    int ids[2] = {0, 1};
    purr_session *host = purr_session_create(&(purr_session_desc){.game = &counted, .tick_rate = 60, .sample = sample, .user = &ids[0]});
    purr_session *guest = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample, .user = &ids[1]});
    double t = 0.0;
    purr_session_start(host, NULL, t);
    PURR_REQUIRE(purr_session_open(host, purr_loopback_endpoint(lossy, 1)));
    purr_session_join(guest, purr_loopback_endpoint(lossy, 2), purr_loopback_address(1), t);
    for (int frame = 0; frame < 120; frame++) {
        t += 1.0 / 60.0;
        purr_loopback_set_time(lossy, t);
        purr_session_update(host, t);
        purr_session_update(guest, t);
    }
    const purr_session_status before = purr_session_status_of(host);
    PURR_REQUIRE(before.client.state == PURR_SESSION_CONNECTED);
    PURR_REQUIRE(purr_session_status_of(guest).client.state == PURR_SESSION_CONNECTED);
    alone_ticks = 0;
    bool alike = true;
    bool moved[2] = {false, false};
    for (int frame = 0; frame < 300; frame++) {
        t += frame % 3 == 0 ? 0.6 / 60.0 : 1.2 / 60.0; // Some updates run no tick, some two
        purr_loopback_set_time(lossy, t);
        purr_session_update(host, t);
        purr_session_update(guest, t);
        alike &= same(purr_session_world(host), purr_session_server_world(host));
        const purr_world *w = purr_session_server_world(host);
        for (int p = 0; p < 2; p++) moved[p] |= w->inputs[p].move.x != 0.0f || w->inputs[p].jump;
    }
    const purr_session_status after = purr_session_status_of(host);
    PURR_CHECK(after.client.state == PURR_SESSION_CONNECTED && after.client.resyncs == 0 && after.client.world_resends == 0);
    const int confirmed = (int)(after.client.verified_tick - before.client.verified_tick);
    PURR_CHECK(confirmed >= 290);
    PURR_CHECK(alone_ticks == confirmed); // The server's ticks, and no other
    PURR_CHECK(after.client.run_ticks == before.client.run_ticks); // ...as the host's player runs none
    PURR_CHECK(after.client.world_bytes == 0); // ...and is sent no world: it took the server's
    PURR_CHECK(alike);
    PURR_CHECK(moved[0] && moved[1]); // The host's input and the guest's, over the lossy network, are in the match
    // The guest's verified world is the server's at that tick, as checked by hash every tick it confirmed
    PURR_CHECK(purr_session_status_of(guest).client.resyncs == 0 && purr_session_status_of(guest).client.world_resends == 0);
    purr_session_destroy(guest);
    purr_session_destroy(host);
    purr_loopback_destroy(lossy);
}

// Hot reloading (purr/host.h): another build of the same game, new code with
// the same layout, takes over the match where it is.
static int new_build_ticks;

static void new_build_tick(void *w, const purr_jobs *jobs)
{
    new_build_ticks++;
    purr_game_api.tick(w, jobs);
}

PURR_TEST(net_a_session_takes_a_new_build_of_its_game)
{
    purr_game new_build = purr_game_api;
    new_build.tick = new_build_tick;
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = session_sample});
    double t = 0.0;
    purr_session_start(s, NULL, t);
    for (int frame = 0; frame < 60; frame++) {
        t += 1.0 / 60.0;
        purr_session_update(s, t);
    }
    const purr_session_status before = purr_session_status_of(s);
    PURR_REQUIRE(before.client.state == PURR_SESSION_CONNECTED);

    new_build_ticks = 0;
    purr_session_set_game(s, &new_build);
    for (int frame = 0; frame < 60; frame++) {
        t += 1.0 / 60.0;
        purr_session_update(s, t);
    }
    const purr_session_status after = purr_session_status_of(s);
    PURR_CHECK(after.client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(after.client.resyncs == 0 && after.client.world_resends == 0);
    PURR_CHECK(after.client.verified_tick >= before.client.verified_tick + 55u); // It went on from where it was
    // This machine's client runs the new build's ticks, and the server, its
    // player alone in the match, takes each from it rather than running it again
    const int confirmed = (int)(after.client.verified_tick - before.client.verified_tick);
    PURR_CHECK(new_build_ticks >= confirmed && new_build_ticks < confirmed + 10);
    PURR_REQUIRE(purr_session_world(s) != NULL);
    PURR_CHECK(same(purr_session_world(s), purr_session_server_world(s)));
    purr_session_event e;
    bool disconnected = false;
    while (purr_session_next_event(s, &e)) disconnected |= e.kind == PURR_SESSION_DISCONNECTED_EVENT;
    PURR_CHECK(!disconnected);
    purr_session_destroy(s);
}

// A build with another data layout, carried over (purr_session_migrate): here
// the same game under another hash, carried over by copying, so the match
// must go on exactly as it would have.
static int migrations;

static bool copy_over(void *user, const void *from, void *to)
{
    (void)user;
    migrations++;
    purr_world_copy(to, from);
    return true;
}

PURR_TEST(net_a_session_carries_its_match_over_to_another_layout)
{
    purr_game new_build = purr_game_api;
    new_build.hash ^= 1u;
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = session_sample});
    double t = 0.0;
    purr_session_start(s, NULL, t);
    for (int frame = 0; frame < 60; frame++) {
        t += 1.0 / 60.0;
        purr_session_update(s, t);
    }
    const purr_session_status before = purr_session_status_of(s);
    PURR_REQUIRE(before.client.state == PURR_SESSION_CONNECTED);

    migrations = 0;
    PURR_REQUIRE(purr_session_migrate(s, &new_build, copy_over, NULL));
    PURR_CHECK(migrations == 1);
    for (int frame = 0; frame < 60; frame++) {
        t += 1.0 / 60.0;
        purr_session_update(s, t);
    }
    const purr_session_status after = purr_session_status_of(s);
    PURR_CHECK(after.client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(after.client.resyncs == 0 && after.client.world_resends == 0);
    PURR_CHECK(after.client.verified_tick >= before.client.verified_tick + 55u);
    PURR_CHECK(same(purr_session_world(s), purr_session_server_world(s)));
    purr_session_destroy(s);
}

static void guest_sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    sample(&who[1], tick, input);
}

// Two machines' sessions on one network, until `until`.
static void run_sessions(purr_loopback *network, purr_session *a, purr_session *b, double *t, const double until)
{
    while (*t < until) {
        *t += 1.0 / 60.0;
        purr_loopback_set_time(network, *t);
        purr_session_update(a, *t);
        purr_session_update(b, *t);
    }
}

// Whether `s` is in a match, and the reason it last went offline otherwise.
static bool in_match(purr_session *s, purr_disconnect_reason *reason)
{
    purr_session_event e;
    while (purr_session_next_event(s, &e)) {
        if (e.kind == PURR_SESSION_DISCONNECTED_EVENT) *reason = e.reason;
    }
    return purr_session_status_of(s).client.state == PURR_SESSION_CONNECTED;
}

// Three machines' sessions on one network, until `until`.
static void run_three(purr_loopback *network, purr_session *const s[3], double *t, const double until)
{
    while (*t < until) {
        *t += 1.0 / 60.0;
        purr_loopback_set_time(network, *t);
        for (int i = 0; i < 3; i++) purr_session_update(s[i], *t);
    }
}

// Other machines join a match once it's opened. Closed, it takes no one new,
// and the players in it stay; opened again, it takes them on the network it had.
PURR_TEST(net_a_match_takes_players_while_it_is_open)
{
    purr_loopback *network = purr_loopback_create(77);
    purr_session *host = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = session_sample});
    purr_session *guest = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = guest_sample});
    purr_session *late = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = guest_sample});
    purr_session *const all[3] = {host, guest, late};
    purr_disconnect_reason reason = PURR_DISCONNECT_LEFT;
    double t = 0.0;
    PURR_CHECK(!purr_session_open(host, (purr_transport){0})); // No match to open
    purr_session_start(host, NULL, t);
    PURR_CHECK(!purr_session_open(host, (purr_transport){0})); // No network to open it on yet
    PURR_CHECK(!purr_session_status_of(host).open);

    PURR_REQUIRE(purr_session_open(host, purr_loopback_endpoint(network, 1)));
    PURR_CHECK(purr_session_status_of(host).open);
    purr_session_join(guest, purr_loopback_endpoint(network, 2), purr_loopback_address(1), t);
    run_three(network, all, &t, 1.0);
    PURR_CHECK(in_match(guest, &reason));

    purr_session_close(host);
    PURR_CHECK(!purr_session_status_of(host).open);
    purr_session_join(late, purr_loopback_endpoint(network, 3), purr_loopback_address(1), t);
    run_three(network, all, &t, 1.5);
    PURR_CHECK(!in_match(late, &reason) && reason == PURR_DISCONNECT_CLOSED);
    PURR_CHECK(strcmp(purr_session_status_of(late).client.message, purr_disconnect_sentence(PURR_DISCONNECT_CLOSED)) == 0);
    PURR_CHECK(in_match(guest, &reason)); // Still in
    PURR_CHECK(players_in(purr_session_server_world(host))->joined == 2);

    PURR_CHECK(purr_session_open(host, (purr_transport){0})); // Where it was
    purr_session_join(late, purr_loopback_endpoint(network, 3), purr_loopback_address(1), t);
    run_three(network, all, &t, 2.5);
    PURR_CHECK(in_match(late, &reason));
    PURR_CHECK(players_in(purr_session_server_world(host))->joined == 3);
    PURR_CHECK(!purr_session_open(guest, (purr_transport){0})); // Only the server's machine opens its match

    purr_session_destroy(late);
    purr_session_destroy(guest);
    purr_session_destroy(host);
    purr_loopback_destroy(network);
}

// Whether `s` is in a match; `gone` gets the last Disconnected it reported.
static bool still_in(purr_session *s, purr_session_event *gone)
{
    purr_session_event e;
    while (purr_session_next_event(s, &e)) {
        if (e.kind == PURR_SESSION_DISCONNECTED_EVENT) *gone = e;
    }
    return purr_session_status_of(s).client.state == PURR_SESSION_CONNECTED;
}

// The server's machine sends players away, and they hear why even when the
// network loses packets. A kick isn't a ban: they can join again, as the same
// player, while the match is open.
PURR_TEST(net_a_match_kicks_players)
{
    purr_loopback *network = purr_loopback_create(78);
    purr_loopback_set_conditions(network, (purr_net_conditions){.latency = 0.03, .loss = 0.2});
    purr_session *host = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = session_sample});
    purr_session *guest = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = guest_sample});
    purr_session *late = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = guest_sample});
    purr_session *const all[3] = {host, guest, late};
    purr_session_event gone = {0};
    double t = 0.0;
    purr_session_start(host, NULL, t);
    PURR_REQUIRE(purr_session_open(host, purr_loopback_endpoint(network, 1)));
    purr_session_join(guest, purr_loopback_endpoint(network, 2), purr_loopback_address(1), t);
    purr_session_join(late, purr_loopback_endpoint(network, 3), purr_loopback_address(1), t);
    run_three(network, all, &t, 2.0);
    PURR_REQUIRE(still_in(guest, &gone) && still_in(late, &gone));
    const purr_player_id kicked = purr_session_status_of(guest).client.player;

    // Its own player can't be kicked: it leaves instead.
    purr_session_kick(host, purr_session_status_of(host).client.player, "No");

    // 200 é's are 400 bytes: the message is cut to 127 of them.
    char message[401] = {0};
    for (int i = 0; i < 200; i++) memcpy(message + 2 * i, "\xC3\xA9", 2);
    purr_session_kick(host, kicked, message);
    run_three(network, all, &t, 4.0);
    PURR_CHECK(!still_in(guest, &gone) && gone.reason == PURR_DISCONNECT_KICKED);
    PURR_CHECK(strlen(gone.message) == 254 && memcmp(gone.message, message, 254) == 0);
    PURR_CHECK(still_in(late, &gone) && still_in(host, &gone));
    const Players *players = players_in(purr_session_server_world(host));
    PURR_CHECK(players->joined == 3 && players->left == 1);

    purr_session_join(guest, purr_loopback_endpoint(network, 2), purr_loopback_address(1), t);
    run_three(network, all, &t, 6.0);
    PURR_CHECK(still_in(guest, &gone));
    PURR_CHECK(purr_session_status_of(guest).client.player.id == kicked.id); // The same player

    purr_session_kick_all(host, "The party's over");
    run_three(network, all, &t, 8.0);
    PURR_CHECK(!still_in(guest, &gone) && gone.reason == PURR_DISCONNECT_KICKED);
    PURR_CHECK(strcmp(gone.message, "The party's over") == 0);
    PURR_CHECK(!still_in(late, &gone) && gone.reason == PURR_DISCONNECT_KICKED);
    PURR_CHECK(still_in(host, &gone)); // Its own player plays on, alone
    PURR_CHECK(players_in(purr_session_server_world(host))->left == 3);

    purr_session_destroy(late);
    purr_session_destroy(guest);
    purr_session_destroy(host);
    purr_loopback_destroy(network);
}

// A banned player is sent away as a kicked one is, but hears Banned, and is
// refused with the ban's message each time it comes back, open or closed, as
// the same player (its cookie). It keeps its PlayerID: nobody new gets it.
// Unbanned, it's let in again as that player.
PURR_TEST(net_a_match_bans_players)
{
    purr_loopback *network = purr_loopback_create(80);
    purr_loopback_set_conditions(network, (purr_net_conditions){.latency = 0.03, .loss = 0.2});
    purr_session *host = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = session_sample});
    purr_session *guest = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = guest_sample});
    purr_session *late = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = guest_sample});
    purr_session *const all[3] = {host, guest, late};
    purr_session_event gone = {0};
    double t = 0.0;
    purr_session_start(host, NULL, t);
    PURR_REQUIRE(purr_session_open(host, purr_loopback_endpoint(network, 1)));
    purr_session_join(guest, purr_loopback_endpoint(network, 2), purr_loopback_address(1), t);
    run_three(network, all, &t, 2.0);
    PURR_REQUIRE(still_in(guest, &gone));
    const purr_player_id banned = purr_session_status_of(guest).client.player;
    purr_server *server = purr_session_server(host);
    PURR_REQUIRE(server);

    // Nobody to ban: its own player, a slot nobody played in
    PURR_CHECK(!purr_server_ban(server, purr_session_status_of(host).client.player, "No"));
    PURR_CHECK(!purr_server_ban(server, (purr_player_id){5}, "No"));
    PURR_CHECK(!purr_server_unban(server, banned)); // Not banned

    purr_session_ban(host, banned, "Cheating");
    PURR_CHECK(purr_server_banned(server, banned));
    run_three(network, all, &t, 4.0);
    PURR_CHECK(!still_in(guest, &gone) && gone.reason == PURR_DISCONNECT_BANNED);
    PURR_CHECK(strcmp(gone.message, "Cheating") == 0);
    PURR_CHECK(players_in(purr_session_server_world(host))->left == 1);

    // Coming back, as the same player: refused with the message, whether it heard it was sent away or not
    purr_session_join(guest, purr_loopback_endpoint(network, 2), purr_loopback_address(1), t);
    run_three(network, all, &t, 6.0);
    PURR_CHECK(!still_in(guest, &gone) && gone.reason == PURR_DISCONNECT_BANNED);
    PURR_CHECK(strcmp(gone.message, "Cheating") == 0);
    // ...the same closed
    purr_session_close(host);
    purr_session_join(guest, purr_loopback_endpoint(network, 2), purr_loopback_address(1), t);
    run_three(network, all, &t, 7.5);
    PURR_CHECK(!still_in(guest, &gone) && gone.reason == PURR_DISCONNECT_BANNED);
    PURR_CHECK(purr_session_open(host, (purr_transport){0}));

    // Someone new joins, and gets another slot: the banned player's stays theirs
    purr_session_join(late, purr_loopback_endpoint(network, 3), purr_loopback_address(1), t);
    run_three(network, all, &t, 9.0);
    PURR_REQUIRE(still_in(late, &gone));
    PURR_CHECK(purr_session_status_of(late).client.player.id != banned.id);

    // Unbanned: let in again, as the same player
    PURR_CHECK(purr_server_unban(server, banned));
    PURR_CHECK(!purr_server_banned(server, banned));
    purr_session_join(guest, purr_loopback_endpoint(network, 2), purr_loopback_address(1), t);
    run_three(network, all, &t, 11.0);
    PURR_CHECK(still_in(guest, &gone));
    PURR_CHECK(purr_session_status_of(guest).client.player.id == banned.id);

    // Recovery keeps the ban, with its message
    purr_session_ban(host, banned, "Again");
    run_three(network, all, &t, 12.0);
    PURR_CHECK(!still_in(guest, &gone) && gone.reason == PURR_DISCONNECT_BANNED);
    uint64_t digests[PURR_GAME_PLAYERS];
    uint8_t identities[PURR_GAME_PLAYERS][32];
    char messages[PURR_GAME_PLAYERS][PURR_MESSAGE_BYTES];
    purr_server_recovery recovery = {.digests = digests, .identities = identities, .ban_messages = messages};
    purr_server_recovery_state(server, &recovery);
    const int32_t at = purr_player_index(banned);
    PURR_CHECK(purr_players_has(&recovery.banned, (uint32_t)at) && strcmp(messages[at], "Again") == 0);
    PURR_CHECK(!purr_players_has(&recovery.banned, (uint32_t)purr_player_index(purr_session_status_of(late).client.player)));

    purr_session_destroy(late);
    purr_session_destroy(guest);
    purr_session_destroy(host);
    purr_loopback_destroy(network);
}

// A player whose network lets it send but hears nothing while `deaf`.
static purr_transport hearing;
static bool deaf;

static void deaf_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    (void)self;
    hearing.send(hearing.self, to, data, size);
}

static uint32_t deaf_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    (void)self;
    uint32_t n;
    while ((n = hearing.receive(hearing.self, from, data, capacity)) > 0 && deaf) {
    }
    return deaf ? 0u : n;
}

static void deaf_close(void *self)
{
    (void)self;
    if (hearing.close) hearing.close(hearing.self);
}

static purr_transport sometimes_deaf(const purr_transport t)
{
    hearing = t;
    return (purr_transport){.send = deaf_send, .receive = deaf_receive, .close = deaf_close};
}

// A kicked player who heard nothing of it times out, and hears it the next
// time it joins, before it's let in. Knowing, it can join again.
PURR_TEST(net_a_kicked_player_who_didnt_hear_it_hears_it_coming_back)
{
    purr_loopback *network = purr_loopback_create(79);
    purr_loopback_set_conditions(network, (purr_net_conditions){.latency = 0.02});
    purr_session *host = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = session_sample});
    purr_session *guest = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = guest_sample});
    purr_session_event gone = {0};
    double t = 0.0;
    deaf = false;
    purr_session_start(host, NULL, t);
    PURR_REQUIRE(purr_session_open(host, purr_loopback_endpoint(network, 1)));
    purr_session_join(guest, sometimes_deaf(purr_loopback_endpoint(network, 2)), purr_loopback_address(1), t);
    run_sessions(network, host, guest, &t, 2.0);
    PURR_REQUIRE(still_in(guest, &gone));
    const purr_player_id kicked = purr_session_status_of(guest).client.player;

    deaf = true;
    purr_session_kick(host, kicked, "Bye");
    run_sessions(network, host, guest, &t, 8.0);
    PURR_CHECK(!still_in(guest, &gone) && gone.reason == PURR_DISCONNECT_TIMED_OUT); // It heard nothing

    deaf = false;
    purr_session_join(guest, sometimes_deaf(purr_loopback_endpoint(network, 2)), purr_loopback_address(1), t);
    run_sessions(network, host, guest, &t, 9.0);
    PURR_CHECK(!still_in(guest, &gone) && gone.reason == PURR_DISCONNECT_KICKED);
    PURR_CHECK(strcmp(gone.message, "Bye") == 0);

    purr_session_join(guest, sometimes_deaf(purr_loopback_endpoint(network, 2)), purr_loopback_address(1), t);
    run_sessions(network, host, guest, &t, 11.0);
    PURR_CHECK(still_in(guest, &gone));
    PURR_CHECK(purr_session_status_of(guest).client.player.id == kicked.id); // The same player
    purr_session_destroy(guest);
    purr_session_destroy(host);
    purr_loopback_destroy(network);
}

// A server and a player on another machine: the server's machine reloads
// first, and the other one a moment later.
PURR_TEST(net_a_client_carries_its_match_over_to_another_layout)
{
    purr_game new_build = purr_game_api;
    new_build.hash ^= 1u;
    purr_loopback *network = purr_loopback_create(4242);
    purr_loopback_set_conditions(network, (purr_net_conditions){.latency = 0.03, .jitter = 0.01});
    purr_session *host = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = session_sample});
    purr_session *guest = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = guest_sample});
    double t = 0.0;
    purr_session_start(host, NULL, t);
    PURR_REQUIRE(purr_session_open(host, purr_loopback_endpoint(network, 1)));
    purr_session_join(guest, purr_loopback_endpoint(network, 2), purr_loopback_address(1), t);
    run_sessions(network, host, guest, &t, 2.0);
    const purr_session_status before = purr_session_status_of(guest);
    PURR_REQUIRE(before.client.state == PURR_SESSION_CONNECTED);

    migrations = 0;
    PURR_REQUIRE(purr_session_migrate(host, &new_build, copy_over, NULL));
    run_sessions(network, host, guest, &t, 2.3);
    PURR_REQUIRE(purr_session_migrate(guest, &new_build, copy_over, NULL));
    PURR_CHECK(migrations == 2); // The server's world, and the other machine's verified one
    run_sessions(network, host, guest, &t, 4.5);

    const purr_session_status after = purr_session_status_of(guest);
    PURR_CHECK(after.client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(after.client.player.id == before.client.player.id);
    PURR_CHECK(after.client.resyncs == 0 && after.client.world_resends == 0);
    PURR_CHECK(after.client.verified_tick >= before.client.verified_tick + 120u);
    PURR_CHECK(purr_session_status_of(host).client.resyncs == 0 && purr_session_status_of(host).client.world_resends == 0);
    const Players *players = players_in(purr_session_server_world(host));
    PURR_CHECK(players->joined == 2 && players->left == 0);
    purr_session_destroy(guest);
    purr_session_destroy(host);
    purr_loopback_destroy(network);
}

// Where each build is a program of its own (the web), the next one's session
// goes on from the world the last one left, with this machine's player in it
// already.
PURR_TEST(net_a_session_goes_on_from_a_world)
{
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = session_sample});
    double t = 0.0;
    purr_session_start(s, NULL, t);
    for (int frame = 0; frame < 60; frame++) {
        t += 1.0 / 60.0;
        purr_session_update(s, t);
    }
    const purr_session_status before = purr_session_status_of(s);
    PURR_REQUIRE(before.client.state == PURR_SESSION_CONNECTED);
    purr_world *left = calloc(1, sizeof *left);
    purr_world_copy(left, purr_session_server_world(s));
    const int32_t player = purr_player_index(before.client.player);
    PURR_REQUIRE(player >= 0);
    PURR_REQUIRE(players_in(left)->joined == 1);
    purr_session_destroy(s);

    purr_session *next = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = session_sample});
    t = 0.0;
    purr_player_set in_it = {0};
    purr_players_add(&in_it, (uint32_t)player);
    purr_session_start_from(next, left, in_it, t);
    for (int frame = 0; frame < 60; frame++) {
        t += 1.0 / 60.0;
        purr_session_update(next, t);
    }
    const purr_session_status after = purr_session_status_of(next);
    PURR_CHECK(after.client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(after.client.player.id == before.client.player.id);
    const purr_world *w = purr_session_server_world(next);
    PURR_CHECK(players_in(w)->joined == 1);
    PURR_CHECK(w->Time.tick >= left->Time.tick + 55);
    PURR_CHECK(same(purr_session_world(next), w));
    purr_session_destroy(next);
    purr_world_free(left);
    free(left);
}

PURR_TEST(net_input_packs_and_unpacks)
{
    const Controls in = {.move = {0.25f, -1.0f}, .jump = true};
    uint8_t bytes[16];
    const uint32_t n = purr_game_api.write_input(&in, bytes, sizeof bytes);
    PURR_CHECK(n == purr_game_api.max_input_bytes);
    Controls out;
    PURR_REQUIRE(purr_game_api.read_input(bytes, n, &out));
    PURR_CHECK(memcmp(&in, &out, sizeof in) == 0);
    PURR_CHECK(!purr_game_api.read_input(bytes, n - 1u, &out)); // Too short
}

// As what changed from another input, as frames and players send them: a bit
// for each value that didn't, a float as what flipped in its bits, and back
// exactly.
PURR_TEST(net_input_packs_as_what_changed)
{
    const Controls was = {.move = {0.25f, 0.0f}, .jump = true};
    uint8_t bytes[16];
    Controls out;
    uint32_t n = purr_game_api.write_input_delta(&was, &was, bytes, sizeof bytes);
    PURR_CHECK(n == 1u); // Three bits
    PURR_REQUIRE(purr_game_api.read_input_delta(bytes, n, &was, &out));
    PURR_CHECK(memcmp(&was, &out, sizeof out) == 0);

    // A button let go, and a value whose bits changed, though -0 == 0
    const Controls now = {.move = {0.25f, -0.0f}, .jump = false};
    n = purr_game_api.write_input_delta(&now, &was, bytes, sizeof bytes);
    PURR_CHECK(n == 2u); // 1 + 13 + 1 bits: only the sign changed
    PURR_CHECK(n <= purr_game_api.max_input_bytes);
    PURR_REQUIRE(purr_game_api.read_input_delta(bytes, n, &was, &out));
    PURR_CHECK(memcmp(&now, &out, sizeof out) == 0);
    PURR_CHECK(!purr_game_api.read_input_delta(bytes, 0, &was, &out)); // Too short
}
