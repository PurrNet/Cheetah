#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/net.h"
#include "purr/session.h"
#include "purr_test.h"

// A player's input goes whole in one datagram, after the datagram's own part: purr_input_room (purr/net.h) says how
// long an input a network's datagrams have room for, and no match is opened or joined on a network that hasn't
// room for its game's (purr_session_input_fits). Before, nothing asked: a match went on with such a game, and its
// players' inputs were never sent.
//
// The game is plain data whose input packs to a size a test says, the same in every tick. An input says the tick
// it was sampled for and whose it is, and the rest of it follows from those two, so the world tells in each tick
// whether it ran with that tick's input of each player, every byte of it, or with anything else (an input that
// came late, an older one in its place, none).

#define IR_PLAYERS 3u
#define IR_INPUT_MOST 1029u // purr_input_room(PURR_NET_MTU): the longest input any network takes
#define IR_BALLAST 6000u    // A world of several chunks at every limit
#define IR_QUIET 150u       // Ticks before any input is checked: every player is in and caught up by then

static uint32_t ir_packed = 64u; // What an input packs to

typedef struct ir_world {
    uint32_t ticks, joined, left;
    uint32_t exact[IR_PLAYERS]; // Ticks from IR_QUIET on that ran with the input its player sampled for the tick
    uint32_t other[IR_PLAYERS]; // ...and those that ran with anything else of a player's
    uint8_t input[IR_PLAYERS][IR_INPUT_MOST];
    uint8_t ballast[IR_BALLAST];
} ir_world;

// The input player `user` samples for `tick`: `size` bytes
static void ir_fill(uint8_t *bytes, const uint32_t tick, const uint32_t user, const uint32_t size)
{
    uint32_t x = tick * 2654435761u ^ (user + 1u) * 40503u;
    for (uint32_t i = 0; i < size; i++) {
        x = x * 1664525u + 1013904223u;
        bytes[i] = (uint8_t)(x >> 24);
    }
    memcpy(bytes, &tick, 4);
    bytes[4] = (uint8_t)(user + 1u);
}

static void ir_start(void *world, float dt, const void *start, uint32_t seed)
{
    (void)dt; (void)start; (void)seed;
    ir_world *w = world;
    memset(w, 0, sizeof *w);
    uint32_t x = 2463534242u;
    for (uint32_t i = 0; i < IR_BALLAST; i++) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        w->ballast[i] = (uint8_t)x;
    }
}

static void ir_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    ir_world *w = world;
    for (uint32_t p = 0; p < IR_PLAYERS && w->ticks >= IR_QUIET; p++) {
        const uint8_t *in = w->input[p];
        uint8_t expected[IR_INPUT_MOST];
        uint32_t tick;
        memcpy(&tick, in, 4);
        if (in[4] == 0 && tick == 0) continue; // Nobody's: no player is in this place
        ir_fill(expected, w->ticks, (uint32_t)in[4] - 1u, ir_packed);
        if (tick == w->ticks && memcmp(in, expected, ir_packed) == 0) w->exact[p]++;
        else w->other[p]++;
        for (uint32_t i = 0; i < ir_packed; i += 61u) w->ballast[((size_t)w->ticks * 131u + p * 7919u + i) % IR_BALLAST] ^= in[i];
    }
    w->ticks++;
}

static void ir_copy(void *to, const void *from) { memcpy(to, from, sizeof(ir_world)); }
static uint64_t ir_hash(const void *world) { return purr_hash(world, sizeof(ir_world)); }

static uint32_t ir_pack(const void *world, uint8_t *out, uint32_t capacity)
{
    if (out && capacity >= sizeof(ir_world)) memcpy(out, world, sizeof(ir_world));
    return (uint32_t)sizeof(ir_world);
}

static bool ir_unpack(void *world, const uint8_t *data, uint32_t size)
{
    if (size != sizeof(ir_world)) return false;
    memcpy(world, data, size);
    return true;
}

static uint8_t *ir_pack_delta(const void *world, const void *base, const uint8_t *need, uint32_t need_size, bool assets,
                              uint32_t *size)
{
    (void)base; (void)need; (void)need_size; (void)assets;
    *size = (uint32_t)sizeof(ir_world);
    uint8_t *data = malloc(*size);
    if (data) memcpy(data, world, *size);
    return data;
}

static bool ir_unpack_delta(void *world, const void *base, const uint8_t *data, uint32_t size)
{
    (void)base;
    return ir_unpack(world, data, size);
}

static void ir_joined(void *world, purr_player_id player) { (void)player; ((ir_world *)world)->joined++; }
static void ir_left(void *world, purr_player_id player) { (void)player; ((ir_world *)world)->left++; }

static bool ir_read(const uint8_t *data, uint32_t size, void *input)
{
    if (size != ir_packed) return false;
    memset(input, 0, IR_INPUT_MOST);
    memcpy(input, data, size);
    return true;
}

static bool ir_read_delta(const uint8_t *data, uint32_t size, const void *previous, void *input)
{
    (void)previous;
    return ir_read(data, size, input);
}

static uint32_t ir_write(const void *input, uint8_t *data, uint32_t capacity)
{
    if (capacity < ir_packed) return 0;
    memcpy(data, input, ir_packed);
    return ir_packed;
}

static void ir_set(void *world, purr_player_id player, const void *input)
{
    const int32_t index = purr_player_index(player);
    if (index >= 0 && (uint32_t)index < IR_PLAYERS) memcpy(((ir_world *)world)->input[index], input, IR_INPUT_MOST);
}

// The server's machine's input is its player's, and nothing more
static void ir_set_server(void *world, const void *input) { (void)world; (void)input; }

static void ir_get(const void *world, uint32_t slot, void *input)
{
    if (slot < IR_PLAYERS) memcpy(input, ((const ir_world *)world)->input[slot], IR_INPUT_MOST);
    else memset(input, 0, IR_INPUT_MOST);
}

static purr_game ir_game = {
    .hash = 0x1200, .world_size = sizeof(ir_world), .max_players = IR_PLAYERS,
    .input_size = IR_INPUT_MOST, .max_input_bytes = 64u,
    .start = ir_start, .tick = ir_tick, .copy_world = ir_copy, .hash_world = ir_hash,
    .pack_world = ir_pack, .unpack_world = ir_unpack, .pack_delta = ir_pack_delta, .unpack_delta = ir_unpack_delta,
    .player_joined = ir_joined, .player_left = ir_left,
    .read_input = ir_read, .read_input_delta = ir_read_delta, .write_input = ir_write,
    .world_input = ir_get, .set_input = ir_set, .set_server_input = ir_set_server,
};

// The game with an input that packs to `packed` bytes, for the sessions made from here on
static const purr_game *ir_game_of(const uint32_t packed)
{
    ir_packed = packed;
    ir_game.max_input_bytes = packed;
    return &ir_game;
}

// A network that carries `limit` bytes a datagram (0: it says nothing, and carries PURR_NET_MTU), over a loopback
// endpoint: a datagram longer than it carries is lost, as a real one loses or refuses it.
typedef struct ir_wire {
    purr_transport inner;
    uint32_t limit;
    uint32_t sent, over; // Datagrams it was handed, and those longer than it carries
    uint32_t longest;    // The longest it was handed
    bool closed;
} ir_wire;

static void ir_wire_send(void *self, purr_address to, const void *data, uint32_t size)
{
    ir_wire *w = self;
    w->sent++;
    if (size > w->longest) w->longest = size;
    if (size > (w->limit ? w->limit : PURR_NET_MTU)) {
        w->over++;
        return;
    }
    w->inner.send(w->inner.self, to, data, size);
}

static uint32_t ir_wire_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    ir_wire *w = self;
    return w->inner.receive(w->inner.self, from, data, capacity);
}

static void ir_wire_close(void *self) { ((ir_wire *)self)->closed = true; }

static purr_transport ir_wire_on(ir_wire *w, const purr_transport inner, const uint32_t limit)
{
    *w = (ir_wire){.inner = inner, .limit = limit};
    return (purr_transport){.self = w, .send = ir_wire_send, .receive = ir_wire_receive, .close = ir_wire_close,
                            .datagram = limit};
}

// A player's input for a tick: nothing while the match gathers, then the bytes that are that tick's and its own
static void ir_sample(void *user, uint32_t tick, void *input)
{
    memset(input, 0, IR_INPUT_MOST);
    if (tick >= IR_QUIET) ir_fill(input, tick, *(const uint32_t *)user, ir_packed);
}

// A match of three machines, every one on a network that carries `limit` (0: one that says nothing), with the
// longest input such a network has room for: every tick the host ran from IR_QUIET on ran with the input each
// player sampled for it, nothing longer than the network carries was handed to it, and a datagram that held an
// input whole was. `seconds` of it; the conditions of the network between them are `conditions`.
static void ir_play(const uint32_t limit, const double seconds)
{
    const uint32_t carries = limit ? limit : PURR_NET_MTU, packed = purr_input_room(carries);
    const purr_game *game = ir_game_of(packed);
    purr_loopback *net = purr_loopback_create(7171);
    purr_session *sessions[IR_PLAYERS] = {0};
    ir_wire *wires = calloc(IR_PLAYERS, sizeof *wires);
    uint32_t users[IR_PLAYERS];
    uint64_t *hashes = calloc(1024, sizeof *hashes);
    uint32_t *hashed = calloc(1024, sizeof *hashed);
    bool made = net && wires && hashes && hashed;
    for (uint32_t i = 0; made && i < IR_PLAYERS; i++) {
        users[i] = i;
        sessions[i] = purr_session_create(&(purr_session_desc){.game = game, .sample = ir_sample, .user = &users[i]});
        made = sessions[i] != NULL;
    }
    PURR_CHECK(made);
    uint32_t agreed[IR_PLAYERS] = {0}, differed = 0;
    if (made) {
        purr_session_start(sessions[0], NULL, 0);
        PURR_CHECK(purr_session_open(sessions[0], ir_wire_on(&wires[0], purr_loopback_endpoint(net, 1), limit)));
        for (uint32_t i = 1; i < IR_PLAYERS; i++) {
            purr_session_join(sessions[i], ir_wire_on(&wires[i], purr_loopback_endpoint(net, i + 1u), limit),
                              purr_loopback_address(1), 0);
        }
        double now = 0;
        while (now < seconds) {
            now += 1.0 / 120.0;
            purr_loopback_set_time(net, now);
            for (uint32_t i = 0; i < IR_PLAYERS; i++) purr_session_update(sessions[i], now);
            const ir_world *host = purr_session_server_world(sessions[0]);
            if (!host) continue;
            hashes[host->ticks % 1024u] = ir_hash(host);
            hashed[host->ticks % 1024u] = host->ticks;
            for (uint32_t i = 1; i < IR_PLAYERS; i++) {
                const ir_world *verified = purr_session_view(sessions[i]).verified;
                if (!verified || purr_session_status_of(sessions[i]).client.state != PURR_SESSION_CONNECTED) continue;
                if (hashed[verified->ticks % 1024u] != verified->ticks) continue; // A tick the host's hash wasn't kept of
                if (ir_hash(verified) == hashes[verified->ticks % 1024u]) agreed[i]++;
                else differed++;
            }
        }
        const ir_world *world = purr_session_server_world(sessions[0]);
        PURR_CHECK(world != NULL);
        if (world) {
            PURR_CHECK(world->joined == IR_PLAYERS && world->left == 0 && world->ticks > IR_QUIET + 100u);
            for (uint32_t i = 0; i < IR_PLAYERS; i++) {
                const purr_client_status status = purr_session_status_of(sessions[i]).client;
                PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
                const uint32_t slot = status.player.id - 1u;
                PURR_CHECK(slot < IR_PLAYERS);
                if (slot >= IR_PLAYERS) continue;
                // Every tick, and with nothing else: the input was never late, never an older one, never none
                if (world->exact[slot] != world->ticks - IR_QUIET || world->other[slot] != 0) {
                    fprintf(stderr, "input room: at %u bytes a datagram, player %u's input of %u bytes was in %u of %u ticks, "
                            "and %u ran with another\n", (unsigned)carries, (unsigned)i, (unsigned)packed,
                            (unsigned)world->exact[slot], (unsigned)(world->ticks - IR_QUIET), (unsigned)world->other[slot]);
                }
                PURR_CHECK(world->exact[slot] == world->ticks - IR_QUIET && world->other[slot] == 0);
                PURR_CHECK(status.late_ticks == 0);
                PURR_CHECK(status.resyncs == 0 && status.world_resends == 0);
            }
        }
        PURR_CHECK(differed == 0);
        for (uint32_t i = 0; i < IR_PLAYERS; i++) {
            PURR_CHECK(wires[i].over == 0 && wires[i].longest <= carries && !wires[i].closed);
            // A player's datagram held its input whole, and the size before it
            if (i > 0) PURR_CHECK(agreed[i] > 100u && wires[i].longest >= packed + 2u);
        }
    }
    for (uint32_t i = 0; i < IR_PLAYERS; i++) {
        if (sessions[i]) purr_session_destroy(sessions[i]);
    }
    if (net) purr_loopback_destroy(net);
    free(wires);
    free(hashes);
    free(hashed);
    ir_game_of(64u);
}

PURR_TEST(session_input_room_the_longest_input_a_network_takes_is_in_every_tick)
{
    // What a datagram has room for, at the three sizes a match meets: the least a network may carry, a UDP
    // transport's 1,023, and a network that says nothing. The size goes before the input, in one byte under 128
    PURR_CHECK(purr_input_room(PURR_NET_MTU_LEAST) == 629u && purr_input_room(1023u) == 852u);
    PURR_CHECK(purr_input_room(PURR_NET_MTU) == 1029u && purr_input_room(PURR_NET_MTU) == IR_INPUT_MOST);
    PURR_CHECK(purr_input_room(PURR_CLIENT_BEFORE_INPUTS + 1u) == 0u && purr_input_room(PURR_CLIENT_BEFORE_INPUTS + 2u) == 1u);
    PURR_CHECK(purr_input_room(0u) == 0u && purr_input_room(PURR_CLIENT_BEFORE_INPUTS) == 0u);
    PURR_CHECK(purr_input_room(296u) == 126u && purr_input_room(297u) == 127u);
    PURR_CHECK(purr_input_room(298u) == 127u && purr_input_room(299u) == 128u); // 128 takes two bytes for its size
    for (uint32_t datagram = 0; datagram <= PURR_NET_MTU; datagram++) {
        // Whatever it says fits: the datagram's own part, the input's size and the input
        const uint32_t room = purr_input_room(datagram);
        if (room && PURR_CLIENT_BEFORE_INPUTS + (room < 128u ? 1u : 2u) + room > datagram) PURR_CHECK(!"an input of the room it says fits");
    }
    ir_play(PURR_NET_MTU_LEAST, 5.0);
    ir_play(1023u, 5.0);
    ir_play(0u, 5.0);
}

// What purr_session_input_fits says of a game whose input packs to `most` on a network of `limit` bytes a datagram
static bool ir_fits(const uint32_t most, const uint32_t limit, char why[PURR_MESSAGE_BYTES])
{
    const purr_transport network = {.datagram = limit};
    memset(why, 0, PURR_MESSAGE_BYTES);
    return purr_session_input_fits(ir_game_of(most), &network, why, PURR_MESSAGE_BYTES);
}

// Each way into a match on a network of `limit` (0: one that says nothing) with a game whose input packs to `most`:
// all of them take it where the network has room (`fits`), and none where it hasn't, each as it says it does
static void ir_ways_in(const uint32_t limit, const uint32_t most, const bool fits)
{
    const uint32_t carries = limit ? limit : PURR_NET_MTU, room = purr_input_room(carries);
    char why[PURR_MESSAGE_BYTES], part[160];
    {
        // (No words asked for is no fault)
        const purr_transport network = {.datagram = limit};
        PURR_CHECK(purr_session_input_fits(ir_game_of(most), &network, NULL, 0) == fits);
    }
    PURR_CHECK(ir_fits(most, limit, why) == fits);
    if (fits) {
        PURR_CHECK(why[0] == '\0'); // Nothing to say
    } else {
        // The words say the input's size, and either the network's numbers and the datagram that would carry it,
        // or that no network does
        snprintf(part, sizeof part, "this game's input can be up to %u bytes", (unsigned)most);
        PURR_CHECK(strstr(why, part) == why);
        if (most > purr_input_room(PURR_NET_MTU)) {
            PURR_CHECK(strstr(why, "but a match allows at most 1029. Make the input smaller") != NULL);
        } else {
            snprintf(part, sizeof part, "this network's datagrams of %u bytes have room for only %u.",
                     (unsigned)carries, (unsigned)room);
            PURR_CHECK(strstr(why, part) != NULL);
            const uint32_t needs = most + PURR_CLIENT_BEFORE_INPUTS + (most < 128u ? 1u : 2u);
            snprintf(part, sizeof part, "Make the input smaller, or use a network with datagrams of at least %u bytes",
                     (unsigned)needs);
            PURR_CHECK(strstr(why, part) != NULL);
            // ...and a network of that size does take it, where one a byte smaller doesn't
            char other[PURR_MESSAGE_BYTES];
            PURR_CHECK(needs <= PURR_NET_MTU && ir_fits(most, needs, other) && !ir_fits(most, needs - 1u, other));
        }
        PURR_CHECK(strlen(why) + 1u < PURR_MESSAGE_BYTES); // Whole: nothing cut it
    }
    const purr_game *game = ir_game_of(most);
    purr_loopback *net = purr_loopback_create(4242);
    PURR_REQUIRE(net);
    ir_wire wires[4];
    uint32_t user = 0;

    // A server and a client made on it
    purr_server *server = purr_server_create(&(purr_server_desc){.game = game,
        .transports = {ir_wire_on(&wires[0], purr_loopback_endpoint(net, 1), limit)}}, 0);
    PURR_CHECK((server != NULL) == fits);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = game,
        .transport = ir_wire_on(&wires[1], purr_loopback_endpoint(net, 2), limit), .server = purr_loopback_address(1),
        .lead = 2, .sample = ir_sample, .user = &user}, 0);
    PURR_CHECK((client != NULL) == fits);
    if (client) purr_client_destroy(client);
    if (server) purr_server_destroy(server);

    // A session's match opened on it. (A game whose input no network takes starts no match at all: a session's
    // own player is a client of its server.)
    purr_session *host = purr_session_create(&(purr_session_desc){.game = game, .sample = ir_sample, .user = &user});
    PURR_CHECK(host != NULL);
    if (host) {
        purr_session_start(host, NULL, 0);
        const bool starts = most <= purr_input_room(PURR_NET_MTU);
        PURR_CHECK(purr_session_status_of(host).server == starts);
        const bool opened = purr_session_open(host, ir_wire_on(&wires[2], purr_loopback_endpoint(net, 3), limit));
        PURR_CHECK(opened == fits);
        PURR_CHECK(purr_session_status_of(host).open == fits);
        if (!fits) {
            // Its network closed, and the match as it was: this machine still plays it, closed
            PURR_CHECK(wires[2].closed && wires[2].sent == 0);
            PURR_CHECK(purr_session_status_of(host).server == starts);
            if (starts) {
                for (uint32_t i = 0; i < 30u; i++) purr_session_update(host, (double)(i + 1u) / 60.0);
                const ir_world *world = purr_session_server_world(host);
                PURR_CHECK(world && world->ticks > 10u && world->joined == 1u);
                PURR_CHECK(purr_session_status_of(host).client.state == PURR_SESSION_CONNECTED);
            }
        } else {
            PURR_CHECK(!wires[2].closed);
        }
        purr_session_destroy(host);
    }

    // ...and one joined on it
    purr_session *player = purr_session_create(&(purr_session_desc){.game = game, .sample = ir_sample, .user = &user});
    PURR_CHECK(player != NULL);
    if (player) {
        purr_session_join(player, ir_wire_on(&wires[3], purr_loopback_endpoint(net, 4), limit), purr_loopback_address(1), 0);
        const purr_client_status status = purr_session_status_of(player).client;
        if (fits) {
            PURR_CHECK(status.state == PURR_SESSION_CONNECTING && !wires[3].closed);
        } else {
            // Over at once, with the words: its network closed, nothing sent on it
            PURR_CHECK(status.state == PURR_SESSION_OFFLINE && status.reason == PURR_DISCONNECT_FAILED);
            PURR_CHECK(wires[3].closed && wires[3].sent == 0);
            snprintf(part, sizeof part, "This game's input can be up to %u bytes", (unsigned)most);
            PURR_CHECK(strstr(status.message, part) == status.message);
            PURR_CHECK(strcmp(status.message + 1, why + 1) == 0); // The same words but for their first letter
            purr_session_event event;
            bool told = false;
            while (purr_session_next_event(player, &event)) {
                if (event.kind != PURR_SESSION_DISCONNECTED_EVENT) continue;
                told = event.reason == PURR_DISCONNECT_FAILED && strcmp(event.message, status.message) == 0;
            }
            PURR_CHECK(told); // The game's Disconnected hears it
        }
        purr_session_destroy(player);
    }
    purr_loopback_destroy(net);
    ir_game_of(64u);
}

PURR_TEST(session_input_room_a_network_with_no_room_for_the_games_input_is_refused)
{
    static const uint32_t limits[] = {PURR_NET_MTU_LEAST, 1023u, 0u};
    for (uint32_t i = 0; i < sizeof limits / sizeof limits[0]; i++) {
        const uint32_t room = purr_input_room(limits[i] ? limits[i] : PURR_NET_MTU);
        ir_ways_in(limits[i], room, true);
        ir_ways_in(limits[i], room + 1u, false);
    }
    // An input that fits the largest datagram and no smaller network: refused on each of the smaller ones
    ir_ways_in(PURR_NET_MTU_LEAST, 1029u, false);
    ir_ways_in(1023u, 1029u, false);
    // A network that says less than the least is asked as the least (no match is hosted or joined on one:
    // purr_network_match_host), and one that says more than the most as the most
    char why[PURR_MESSAGE_BYTES];
    PURR_CHECK(ir_fits(629u, 300u, why) && !ir_fits(630u, 300u, why));
    PURR_CHECK(strstr(why, "this network's datagrams of 800 bytes have room for only 629") != NULL);
    PURR_CHECK(ir_fits(1029u, 9000u, why) && !ir_fits(1030u, 9000u, why));
    ir_game_of(64u);
}
