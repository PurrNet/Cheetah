// Sessions over real UDP sockets on this machine: a server and two players,
// with a game written by hand in C (purr/session.h only needs its functions).

#define _DEFAULT_SOURCE // setenv under strict C

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/platform.h"
#include "purr/session.h"
#include "purr/time.h"
#include "purr_test.h"

typedef struct world {
    uint32_t tick;
    uint32_t joined;
    int32_t inputs[PURR_PLAYERS_DEFAULT + 1];
    int32_t sum; // Every input, added up every tick
} world;

static void start(void *w, const float dt, const void *s, const uint32_t seed)
{
    (void)dt;
    (void)s;
    (void)seed;
    memset(w, 0, sizeof(world));
}

static void copy(void *to, const void *from)
{
    memcpy(to, from, sizeof(world));
}

static uint64_t hash(const void *w)
{
    return purr_hash(w, sizeof(world));
}

static void tick(void *w, const purr_jobs *jobs)
{
    (void)jobs;
    world *x = w;
    for (uint32_t i = 0; i <= PURR_PLAYERS_DEFAULT; i++) x->sum += x->inputs[i];
    x->tick++;
}

static void joined(void *w, const purr_player_id player)
{
    (void)player;
    ((world *)w)->joined++;
}

static void left(void *w, const purr_player_id player)
{
    (void)w;
    (void)player;
}

static void set_input(void *w, const purr_player_id player, const void *input)
{
    const int32_t index = purr_player_index(player);
    if (index >= 0) memcpy(&((world *)w)->inputs[index], input, 4);
}

static void set_server_input(void *w, const void *input)
{
    memcpy(&((world *)w)->inputs[PURR_PLAYERS_DEFAULT], input, 4);
}

static uint32_t write_input(const void *input, uint8_t *out, const uint32_t capacity)
{
    if (capacity < 4) return 0;
    memcpy(out, input, 4);
    return 4;
}

static bool read_input(const uint8_t *data, const uint32_t size, void *input)
{
    if (size < 4) return false;
    memcpy(input, data, 4);
    return true;
}

// The world as bytes, to send it: plain data, all of it, whatever the
// receiver has.
static uint8_t *pack(const void *w, const void *base, const uint8_t *need, const uint32_t need_size, bool assets, uint32_t *size)
{
    (void)base;
    (void)need;
    (void)need_size;
    (void)assets;
    uint8_t *out = malloc(sizeof(world));
    if (!out) abort();
    memcpy(out, w, sizeof(world));
    *size = sizeof(world);
    return out;
}

static bool unpack(void *w, const void *base, const uint8_t *data, const uint32_t size)
{
    (void)base;
    if (size != sizeof(world)) return false;
    memcpy(w, data, size);
    return true;
}

static const purr_game game = {
    .hash = 42,
    .world_size = sizeof(world),
    .input_size = 4,
    .max_input_bytes = 4,
    .start = start,
    .tick = tick,
    .copy_world = copy,
    .hash_world = hash,
    .pack_delta = pack,
    .unpack_delta = unpack,
    .player_joined = joined,
    .player_left = left,
    .set_input = set_input,
    .set_server_input = set_server_input,
    .write_input = write_input,
    .read_input = read_input,
};

static void sample(void *user, const uint32_t t, void *input)
{
    const int32_t value = (int32_t)(t / 10u) * *(const int32_t *)user;
    memcpy(input, &value, 4);
}

typedef struct receiver {
    purr_transport transport;
    bool paused;
} receiver;

static void send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    const receiver *r = self;
    r->transport.send(r->transport.self, to, data, size);
}

static uint32_t receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    const receiver *r = self;
    return r->paused ? 0u : r->transport.receive(r->transport.self, from, data, capacity);
}

static void close_receiver(void *self)
{
    const receiver *r = self;
    r->transport.close(r->transport.self);
}

static bool drain(purr_server *server, purr_client *const clients[2], const double now, const uint32_t through)
{
    const uint64_t began = purr_time_now_ns();
    for (;;) {
        purr_server_update(server, now);
        bool complete = true;
        for (int i = 0; i < 2; i++) {
            purr_client_update(clients[i], now);
            const purr_client_status s = purr_client_status_of(clients[i]);
            complete &= s.state == PURR_SESSION_CONNECTED && s.verified_tick >= through;
        }
        if (complete) return true;
        if (purr_time_now_ns() - began >= 5000000000ull) return false;
        purr_yield();
    }
}

static void players_play_together(const bool delayed)
{
    // A free port: the first that opens
    purr_transport network;
    uint16_t port = 47000;
    while (!purr_platform_udp_open_local(port, &network) && port < 47100) port++;
    PURR_REQUIRE(port < 47100);
    double now = 0.0;
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &game, .tick_rate = 60, .transports = {network}}, now);
    PURR_REQUIRE(server != NULL);

    purr_address address;
    char text[32];
    snprintf(text, sizeof text, "localhost:%u", (unsigned)port);
    PURR_REQUIRE(purr_platform_resolve(text, 1, &address));
    PURR_CHECK(address.host == 0x7F000001u && address.port == port);

    int32_t factors[2] = {1, 3};
    purr_client *clients[2];
    receiver receivers[2] = {0};
    for (int i = 0; i < 2; i++) {
        PURR_REQUIRE(purr_platform_udp_open_local(0, &receivers[i].transport));
        const purr_transport t = {.self = &receivers[i], .send = send, .receive = receive, .close = close_receiver};
        clients[i] = purr_client_create(&(purr_client_desc){.game = &game, .transport = t, .server = address,
                                                            .sample = sample, .user = &factors[i], .lead = 2},
                                        now);
        PURR_REQUIRE(clients[i] != NULL);
    }
    for (int frame = 0; frame < 240; frame++) {
        now += 1.0 / 60.0;
        for (int i = 0; i < 2; i++) {
            receivers[i].paused = delayed && frame >= 224;
            purr_client_update(clients[i], now);
        }
        purr_server_update(server, now);
        // Don't let simulated seconds outrun delivery by the real sockets:
        // finish this tick before advancing the clock, except while testing
        // the deliberately withheld final receives.
        if (!receivers[0].paused) {
            const uint32_t through = purr_server_tick(server);
            const bool ready = drain(server, clients, now, through);
            PURR_CHECK(ready);
            PURR_CHECK(purr_server_tick(server) == through);
            if (!ready) break;
        }
    }
    const uint32_t through = purr_server_tick(server);
    for (int i = 0; i < 2; i++) {
        if (delayed) PURR_CHECK(purr_client_status_of(clients[i]).verified_tick + 10u <= through);
        receivers[i].paused = false;
    }
    // The simulation's four seconds can run before the kernel delivers its
    // datagrams. Finish receiving those ticks without advancing the match.
    PURR_CHECK(drain(server, clients, now, through));
    PURR_CHECK(purr_server_tick(server) == through);
    const world *w = purr_server_world(server);
    PURR_CHECK(w->joined == 2);
    PURR_CHECK(w->sum != 0);
    for (int i = 0; i < 2; i++) {
        const purr_client_status s = purr_client_status_of(clients[i]);
        PURR_CHECK(s.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(s.resyncs == 0 && s.world_resends == 0);
        PURR_CHECK(s.verified_tick + 10u > purr_server_tick(server));
        PURR_CHECK(s.verified_tick == through);
        purr_client_destroy(clients[i]);
    }
    purr_server_destroy(server);
}

PURR_TEST(udp_players_play_together)
{
    players_play_together(false);
}

// A ping is the network's round trip: the sockets say when each datagram
// arrived, so the wait for the frame that reads it is no part of it. Frames
// here are 60 ms apart, in real time, on one machine: an answer takes a frame
// to be read, and the network next to nothing. The least of the pings is
// what's checked, as a machine busy with other things can note one late.
PURR_TEST(udp_a_ping_counts_no_wait_for_a_frame)
{
    purr_transport network;
    uint16_t port = 47200;
    while (!purr_platform_udp_open_local(port, &network) && port < 47300) port++;
    PURR_REQUIRE(port < 47300);
    PURR_REQUIRE(network.clock != NULL && network.arrived != NULL);
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &game, .tick_rate = 60, .transports = {network}}, 0.0);
    PURR_REQUIRE(server != NULL);
    purr_transport joining;
    PURR_REQUIRE(purr_platform_udp_open_local(0, &joining));
    int32_t factor = 1;
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &game, .transport = joining,
                                                                 .server = {PURR_ADDRESS_IPV4, 0x7F000001u, port},
                                                                 .sample = sample, .user = &factor, .lead = 2},
                                             0.0);
    PURR_REQUIRE(client != NULL);

    const uint64_t began = purr_time_now_ns();
    const uint64_t frame_ns = 60000000ull;
    uint64_t last = began;
    uint32_t least = UINT32_MAX;
    uint32_t answer = 0;
    int measured = 0;
    for (int frame = 1; frame <= 200 && measured < 20; frame++) {
        // Each frame 60 ms after the last, at the least: a busy machine makes
        // it more, and never less, as frames kept to a schedule would be
        // while they catch up
        while (purr_time_now_ns() - last < frame_ns) purr_yield();
        last = purr_time_now_ns();
        const double now = (double)(last - began) * 1e-9;
        purr_server_update(server, now);
        purr_client_update(client, now);
        const purr_client_status s = purr_client_status_of(client);
        if (s.state != PURR_SESSION_CONNECTED || frame < 8) continue;
        if (s.ping_ms < least) least = s.ping_ms;
        answer = s.answer_ms;
        measured++;
    }
    PURR_CHECK(measured == 20);
    PURR_CHECK(answer >= 50u); // A frame, to read it
    PURR_CHECK(least < 30u);   // ...of which the network took next to none
    purr_client_destroy(client);
    purr_server_destroy(server);
}

PURR_TEST(udp_players_play_together_after_delayed_receive)
{
    players_play_together(true);
}

PURR_TEST(udp_addresses)
{
    purr_address a;
    PURR_CHECK(purr_platform_resolve("192.168.1.5", 7777, &a) && a.host == 0xC0A80105u && a.port == 7777);
    PURR_CHECK(purr_platform_resolve("10.0.0.1:1234", 7777, &a) && a.host == 0x0A000001u && a.port == 1234);
    PURR_CHECK(!purr_platform_resolve("10.0.0.1:99999", 7777, &a));
    PURR_CHECK(!purr_platform_resolve("", 7777, &a));
}

// Session.invite where there's no page to link to: the room's code itself,
// or what a game's own network says, whole; "" for none.
PURR_TEST(rooms_invite_off_the_web_is_the_room)
{
    char invite[PURR_INVITE_BYTES];
    purr_platform_room_invite("K7QF2M", invite, sizeof invite);
    PURR_CHECK(strcmp(invite, "K7QF2M") == 0);
    purr_platform_room_invite("127.0.0.1:50123", invite, sizeof invite);
    PURR_CHECK(strcmp(invite, "127.0.0.1:50123") == 0);
    purr_platform_room_invite("", invite, sizeof invite);
    PURR_CHECK(invite[0] == '\0');
    purr_platform_room_invite(NULL, invite, sizeof invite);
    PURR_CHECK(invite[0] == '\0');
    char small[4] = "abc";
    purr_platform_room_invite("K7QF2M", small, sizeof small);
    PURR_CHECK(strcmp(small, "K7Q") == 0);
    purr_platform_room_invite("K7QF2M", small, 0); // Nothing written
    PURR_CHECK(strcmp(small, "K7Q") == 0);
}

static void set_variable(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value ? value : ""); // (Empty takes it out)
#else
    if (value) setenv(name, value, 1);
    else unsetenv(name);
#endif
}

// Each call's packet is its own: one an earlier call sent again, which came after it had its answer, is none of this one's
static bool arrives(const purr_transport *from, const purr_transport *at, const purr_address to)
{
    static uint32_t calls;
    char got[32], sent[32];
    const uint32_t size = (uint32_t)snprintf(sent, sizeof sent, "hello %u", ++calls);
    for (int tries = 0; tries < 5; tries++) {
        from->send(from->self, to, sent, size);
        for (const uint64_t began = purr_time_now_ns(); purr_time_now_ns() - began < 40000000ull; purr_yield()) {
            purr_address who;
            if (at->receive(at->self, &who, got, sizeof got) == size && memcmp(got, sent, size) == 0) return true;
        }
    }
    return false;
}

// A match hosted by a run nobody watches (PURR_HIDDEN) is reached from this machine alone: its port isn't open to the
// network, and it opens no room on the public relay
PURR_TEST(udp_a_hidden_host_stays_on_this_machine)
{
    char was[8] = "", relay[256] = "";
    snprintf(was, sizeof was, "%s", getenv("PURR_HIDDEN") ? getenv("PURR_HIDDEN") : "");
    snprintf(relay, sizeof relay, "%s", getenv("PURR_RELAY") ? getenv("PURR_RELAY") : "");
    set_variable("PURR_HIDDEN", "1");
    set_variable("PURR_RELAY", NULL);
    purr_transport host = {0}, near = {0}, open = {0};
    uint16_t port = 47310, open_port = 47360;
    PURR_REQUIRE(purr_platform_udp_open_local(0, &near));
    while (port < 47350 && !purr_platform_host_open(NULL, port, &host)) port++;
    PURR_REQUIRE(port < 47350);
    PURR_CHECK(host.receive == near.receive); // UDP's own, with no room beside it
    purr_address here = {0};
    PURR_REQUIRE(purr_platform_resolve("127.0.0.1", port, &here));
    PURR_CHECK(arrives(&near, &host, here));

    // By the address this machine has on its network, where it has one: a socket open to it hears there, and the host doesn't
#ifdef _WIN32
    const char *name = getenv("COMPUTERNAME");
#else
    const char *name = getenv("HOSTNAME");
#endif
    purr_address outside = {0};
    if (name && purr_platform_resolve(name, port, &outside) && outside.host >> 24 != 127u) {
        while (open_port < 47400 && !purr_platform_udp_open(open_port, &open)) open_port++;
        PURR_REQUIRE(open_port < 47400);
        purr_address there = outside;
        there.port = open_port;
        if (arrives(&open, &open, there)) PURR_CHECK(!arrives(&open, &host, outside));
        else printf("    this machine doesn't hear itself on its network: only its own address was checked\n");
        open.close(open.self);
    }
    near.close(near.self);
    host.close(host.self);
    set_variable("PURR_HIDDEN", was);
    set_variable("PURR_RELAY", relay);
}
