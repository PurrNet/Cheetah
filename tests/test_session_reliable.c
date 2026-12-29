// Matches over a connection that brings everything, once and in order, as a WebSocket does (purr_transport.reliable), and
// how long a player waits in the room of a host that's gone.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/session.h"
#include "purr_test.h"

enum { PLAYERS = 3, WAITING = 4096, BLOB = 40 * 1024 };

typedef struct small_world {
    uint32_t tick, joined, left;
    uint32_t inputs[PURR_PLAYERS_DEFAULT + 1];
    uint32_t blob[BLOB / 4]; // So the world is sent in many parts
} small_world;

static void small_start(void *w, const float dt, const void *start, const uint32_t seed)
{
    (void)dt; (void)start; (void)seed;
    memset(w, 0, sizeof(small_world));
    uint32_t word = 0x719AF28Du;
    for (uint32_t i = 0; i < BLOB / 4; i++) {
        word ^= word << 13; word ^= word >> 17; word ^= word << 5;
        ((small_world *)w)->blob[i] = word;
    }
}
static void small_copy(void *to, const void *from) { memcpy(to, from, sizeof(small_world)); }
static uint64_t small_hash(const void *w) { return purr_hash(w, sizeof(small_world)); }
static void small_joined(void *w, const purr_player_id player) { (void)player; ((small_world *)w)->joined++; }
static void small_left(void *w, const purr_player_id player) { (void)player; ((small_world *)w)->left++; }
static void small_set_server(void *w, const void *input) { memcpy(&((small_world *)w)->inputs[PURR_PLAYERS_DEFAULT], input, 4); }
static void small_tick(void *w, const purr_jobs *jobs)
{
    (void)jobs;
    small_world *world = w;
    world->tick++;
    for (uint32_t i = 0; i < PURR_PLAYERS_DEFAULT; i++) world->blob[i] += world->inputs[i]; // Each input counts, in its tick
}
static void small_set(void *w, const purr_player_id player, const void *input)
{
    const int32_t index = purr_player_index(player);
    if (index >= 0) memcpy(&((small_world *)w)->inputs[index], input, 4);
}
static uint32_t small_write(const void *input, uint8_t *out, const uint32_t capacity)
{
    if (capacity < 4) return 0;
    memcpy(out, input, 4);
    return 4;
}
static bool small_read(const uint8_t *data, const uint32_t size, void *input)
{
    if (size < 4) return false;
    memcpy(input, data, 4);
    return true;
}
static uint8_t *small_pack(const void *w, const void *base, const uint8_t *need, const uint32_t need_size, const bool assets,
                           uint32_t *size)
{
    (void)base; (void)need; (void)need_size; (void)assets;
    uint8_t *out = malloc(sizeof(small_world));
    if (!out) abort();
    memcpy(out, w, sizeof(small_world));
    *size = sizeof(small_world);
    return out;
}
static bool small_unpack(void *w, const void *base, const uint8_t *data, const uint32_t size)
{
    (void)base;
    if (size != sizeof(small_world)) return false;
    memcpy(w, data, size);
    return true;
}
static uint32_t input_of(const uint32_t tick, const uint32_t player) // Another each tick
{
    return tick * 2654435761u + player;
}
static void small_sample(void *user, const uint32_t tick, void *input)
{
    const uint32_t value = input_of(tick, (uint32_t)(uintptr_t)user);
    memcpy(input, &value, 4);
}

static const purr_game small_game = {
    .hash = 11, .world_size = sizeof(small_world), .input_size = 4, .max_input_bytes = 4, .host_migration = true,
    .start = small_start, .tick = small_tick, .copy_world = small_copy, .hash_world = small_hash, .pack_delta = small_pack,
    .unpack_delta = small_unpack, .player_joined = small_joined, .player_left = small_left, .set_input = small_set,
    .set_server_input = small_set_server, .write_input = small_write, .read_input = small_read,
};

// ---------------------------------------------------------------------------
// The room's relay: what a machine sends comes LATENCY later and in order, never while the relay's connections stand still,
// which is what a lost packet does to one, and not at all while they're down

#define LATENCY 0.04
#define ALL UINT32_MAX // Every machine's connection may lose some

typedef struct letter {
    double at;
    uint32_t to, from, size;
    uint8_t data[PURR_NET_MTU];
} letter;

typedef struct relay {
    double now, stands_until;
    bool down;
    uint32_t loses;  // The machines whose own connection may lose some, a bit each...
    uint32_t lost;   // ...and one in how many datagrams is, on its way to one or from one, 0 for none
    uint32_t luck;
    uint32_t sent;   // Datagrams...
    uint64_t bytes;  // ...and their bytes
    uint32_t oldest, newest; // Of `letters`, a ring
    letter letters[WAITING];
} relay;

typedef struct machine {
    relay *relay;
    uint32_t number;
} machine;

static void machine_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    const machine *m = self;
    relay *r = m->relay;
    r->sent++;
    r->bytes += size;
    if (r->down || r->newest - r->oldest == WAITING) return;
    r->luck = r->luck * 1664525u + 1013904223u;
    if (r->lost && ((r->loses >> m->number | r->loses >> to.host) & 1u) && (r->luck >> 16) % r->lost == 0u) return;
    letter *l = &r->letters[r->newest++ % WAITING];
    *l = (letter){.at = r->now + LATENCY, .to = to.host, .from = m->number, .size = size};
    memcpy(l->data, data, size);
}

static uint32_t machine_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    const machine *m = self;
    relay *r = m->relay;
    if (r->now < r->stands_until) return 0;
    while (r->oldest != r->newest && r->letters[r->oldest % WAITING].to == 0u) r->oldest++;
    for (uint32_t i = r->oldest; i != r->newest; i++) {
        letter *l = &r->letters[i % WAITING];
        if (l->at > r->now) break;
        if (l->to != m->number || l->size > capacity) continue;
        *from = (purr_address){PURR_ADDRESS_ROOM, l->from, 0};
        memcpy(data, l->data, l->size);
        l->to = 0u; // Taken
        return l->size;
    }
    return 0;
}

static bool machine_reliable(void *self, const purr_address to)
{
    (void)to;
    const machine *m = self;
    return !(m->relay->loses >> m->number & 1u);
}

typedef struct match {
    uint32_t missed; // Inputs of the others that weren't there as the host ran their tick
    relay *relay;
    machine machines[PLAYERS];
    purr_session *sessions[PLAYERS];
} match;

static purr_transport machine_transport(match *m, const uint32_t i)
{
    m->machines[i] = (machine){m->relay, i + 1u};
    return (purr_transport){.self = &m->machines[i], .send = machine_send, .receive = machine_receive, .reliable = machine_reliable};
}

static void run_for(match *m, const double seconds)
{
    const double until = m->relay->now + seconds;
    while (m->relay->now < until) {
        m->relay->now += 1.0 / 60.0;
        for (uint32_t i = 0; i < PLAYERS; i++) if (m->sessions[i]) purr_session_update(m->sessions[i], m->relay->now);
        const small_world *w = m->sessions[0] ? purr_session_server_world(m->sessions[0]) : NULL;
        for (uint32_t i = 1; w && w->tick && i < PLAYERS; i++) m->missed += w->inputs[i] != input_of(w->tick - 1u, i + 1u);
    }
}

static bool all_in(const match *m)
{
    for (uint32_t i = 0; i < PLAYERS; i++) {
        if (m->sessions[i] && purr_session_status_of(m->sessions[i]).client.state != PURR_SESSION_CONNECTED) return false;
    }
    return true;
}

static void match_open(match *m, const uint32_t loses)
{
    memset(m, 0, sizeof *m);
    m->relay = calloc(1, sizeof *m->relay);
    if (!m->relay) abort();
    m->relay->loses = loses;
    for (uint32_t i = 0; i < PLAYERS; i++) {
        m->sessions[i] = purr_session_create(&(purr_session_desc){.game = &small_game, .tick_rate = 60, .sample = small_sample,
                                                                 .user = (void *)(uintptr_t)(i + 1u)});
    }
    purr_session_start(m->sessions[0], NULL, 0.0);
    purr_session_open(m->sessions[0], machine_transport(m, 0));
    purr_session_set_room(m->sessions[0], "ABCDEF", "key");
    for (uint32_t i = 1; i < PLAYERS; i++) {
        purr_session_join(m->sessions[i], machine_transport(m, i), (purr_address){PURR_ADDRESS_ROOM, 1u, 0}, 0.0);
    }
}

static void match_close(match *m)
{
    for (uint32_t i = 0; i < PLAYERS; i++) if (m->sessions[i]) purr_session_destroy(m->sessions[i]);
    free(m->relay);
}

// Every player has the host's world as it was, whatever the way there did
static bool agree(const match *m)
{
    for (uint32_t i = 1; i < PLAYERS; i++) {
        const purr_client_status s = purr_session_status_of(m->sessions[i]).client;
        const small_world *host = purr_session_server_world(m->sessions[0]);
        if (s.resyncs || s.world_resends || !host || s.verified_tick + 30u < host->tick) return false;
    }
    return true;
}

// What a match sends in `seconds` with nothing lost, after its players joined and its first count of what's lost
static uint64_t steady_bytes(const uint32_t loses, const double seconds, uint64_t *joining)
{
    match m;
    match_open(&m, loses);
    run_for(&m, 1.0);
    PURR_CHECK(all_in(&m));
    *joining = m.relay->bytes;
    run_for(&m, 4.0);
    const uint64_t before = m.relay->bytes;
    m.missed = 0;
    run_for(&m, seconds);
    const uint64_t took = m.relay->bytes - before;
    PURR_CHECK(agree(&m) && m.missed == 0);
    match_close(&m);
    return took;
}

PURR_TEST(session_reliable_sends_everything_once)
{
    uint64_t joining, joining_twice;
    const uint64_t once = steady_bytes(0u, 5.0, &joining), twice = steady_bytes(ALL, 5.0, &joining_twice);
    printf("    over a reliable connection %.1f KB a second, over one that loses some %.1f; joining %.1f KB and %.1f\n",
           (double)once / 5000.0, (double)twice / 5000.0, (double)joining / 1000.0, (double)joining_twice / 1000.0);
    PURR_CHECK(once * 10u < twice * 9u);
    PURR_CHECK(joining <= joining_twice);
}

// A packet of the connection's is lost: everything behind it waits. What's sent meanwhile is what's new, and nothing again
PURR_TEST(session_reliable_sends_nothing_again_while_the_connection_stands_still)
{
    match m;
    match_open(&m, 0u);
    run_for(&m, 3.0);
    PURR_REQUIRE(all_in(&m));
    uint64_t before = m.relay->bytes;
    run_for(&m, 1.0);
    const uint64_t steady = m.relay->bytes - before;
    before = m.relay->bytes;
    m.relay->stands_until = m.relay->now + 1.0;
    run_for(&m, 1.0);
    const uint64_t standing = m.relay->bytes - before;
    printf("    %.1f KB a second, and %.1f while nothing came\n", (double)steady / 1000.0, (double)standing / 1000.0);
    PURR_CHECK(standing < steady * 2u);
    run_for(&m, 2.0);
    PURR_CHECK(all_in(&m) && agree(&m));
    match_close(&m);
}

// The connection was lost, with what was on its way, and made again: what's missing goes again
PURR_TEST(session_reliable_goes_on_over_a_connection_made_again)
{
    match m;
    match_open(&m, 0u);
    run_for(&m, 3.0);
    PURR_REQUIRE(all_in(&m));
    const uint32_t tick = purr_session_status_of(m.sessions[1]).client.verified_tick;
    m.relay->down = true;
    run_for(&m, 0.7);
    m.relay->down = false;
    run_for(&m, 1.0);
    m.missed = 0;
    run_for(&m, 1.0);
    PURR_CHECK(all_in(&m) && agree(&m) && m.missed == 0);
    PURR_CHECK(purr_session_status_of(m.sessions[1]).client.verified_tick > tick + 60u);
    match_close(&m);
}

// Players whose way to the relay brings everything, in the match of a host whose way loses some: what they send can be
// lost after the relay, which only the host's end knows. So it goes as over any connection that loses some, both ways
PURR_TEST(session_reliable_is_what_both_ends_are)
{
    const uint32_t loses[3] = {ALL, 1u << 1u, 1u << 2u}; // Everyone's, the host's, one player's
    uint32_t missed[3];
    uint64_t bytes[3];
    for (uint32_t i = 0; i < 3; i++) {
        match m;
        match_open(&m, loses[i]);
        run_for(&m, 3.0);
        PURR_REQUIRE(all_in(&m));
        m.relay->lost = 20u;
        run_for(&m, 2.0);
        m.missed = 0;
        const uint64_t before = m.relay->bytes;
        run_for(&m, 20.0);
        missed[i] = m.missed;
        bytes[i] = m.relay->bytes - before;
        printf("    %.1f KB a second, %u inputs late\n", (double)bytes[i] / 20000.0, (unsigned)missed[i]);
        PURR_CHECK(all_in(&m) && agree(&m));
        match_close(&m);
    }
    PURR_CHECK(bytes[1] == bytes[0] && missed[1] == missed[0]); // Everything goes past the host's
    PURR_CHECK(bytes[2] < bytes[0] && missed[2] < missed[0]);   // The other player's goes once
}

// The host's machine is gone, and the relay takes 30 seconds to notice, as one does that it was reached by over WebRTC: a
// player asks for the room meanwhile, finds it has its host yet, and is back in it. It waits there until the relay closes the
// room, then has the match, rather than give up as one does on a room whose host never answers
PURR_TEST(session_waits_for_a_room_its_last_host_has_yet)
{
    match m;
    match_open(&m, 0u);
    run_for(&m, 3.0);
    PURR_REQUIRE(all_in(&m));
    const purr_player_id was = purr_session_status_of(m.sessions[1]).client.player;
    purr_session *gone = m.sessions[0];
    m.sessions[0] = NULL;
    m.relay->down = true;
    run_for(&m, 5.2);
    char code[PURR_ROOM_CODE_LENGTH + 1], key[PURR_ROOM_KEY_LENGTH + 1];
    PURR_REQUIRE(purr_session_migrating(m.sessions[1], code, key));
    purr_session_join(m.sessions[1], machine_transport(&m, 1), (purr_address){PURR_ADDRESS_ROOM, 1u, 0}, m.relay->now);
    run_for(&m, 26.8);
    PURR_CHECK(purr_session_status_of(m.sessions[1]).client.state == PURR_SESSION_CONNECTING);
    purr_session_room_lost(m.sessions[1], "");
    PURR_REQUIRE(purr_session_migrating(m.sessions[1], code, key));
    m.relay->down = false;
    purr_session_take_over(m.sessions[1], machine_transport(&m, 1), m.relay->now);
    run_for(&m, 1.0);
    const purr_session_status now = purr_session_status_of(m.sessions[1]);
    PURR_CHECK(now.server && now.client.state == PURR_SESSION_CONNECTED && now.client.player.id == was.id);
    purr_session_destroy(gone);
    match_close(&m);
}

// A game that stands still as it joins, loading its level, for longer than its host keeps one that said hello and never
// wrote back (HELLO_TIMEOUT): it says hello again, rather than wait for a host that forgot it
PURR_TEST(session_joins_after_its_machine_stood_still)
{
    match m;
    match_open(&m, 0u);
    run_for(&m, 0.06); // Its hello is there, and the host's welcome on its way
    purr_session *still = m.sessions[1];
    m.sessions[1] = NULL;
    run_for(&m, 3.0);
    m.sessions[1] = still;
    run_for(&m, 3.5);
    PURR_CHECK(all_in(&m) && agree(&m));
    match_close(&m);
}
