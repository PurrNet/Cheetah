#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/network.h"
#include "purr/session.h"
#include "purr/shard.h"
#include "purr/time.h"
#if __has_feature(address_sanitizer)
#include <sanitizer/allocator_interface.h>
#endif
#include "purr_test.h"

// A match on networks that carry less than PURR_NET_MTU (purr_transport.datagram): a session hands such a network
// nothing longer than it says, the two ends of a connection keep to the lesser of theirs, and what the match is
// doesn't depend on any of it. The game is plain data, sized so that everything a session sends in parts goes in
// several at every limit: a world of 48 KB (its chunks, and their spares where datagrams are lost), four players'
// inputs of 300 bytes each in every tick (its pieces), commands on both sides of what a datagram has room for (whole,
// and as an upload), and one of 5,000 bytes (an upload, then a download to every player).

#define DG_PLAYERS 4u
#define DG_INPUT 300u
#define DG_BALLAST 48000u
#define DG_QUIET 150u // Ticks before any input changes the world: every player is in and caught up by then, at every limit
#define DG_PINNED 320u // The tick whose world a run is compared by

typedef struct dg_world {
    uint32_t ticks, joined, left;
    uint32_t messages; // Shard messages taken (dg_receive), in a game that takes them...
    uint32_t sequence[DG_PLAYERS], count[DG_PLAYERS];
    uint64_t commands[DG_PLAYERS]; // Each player's commands' bytes, in the order they ran
    uint64_t message_bytes;        // ...and their bytes, in the order they were taken
    uint8_t input[DG_PLAYERS][DG_INPUT];
    uint8_t ballast[DG_BALLAST];
} dg_world;

static void dg_start(void *world, float dt, const void *start, uint32_t seed)
{
    (void)dt; (void)start; (void)seed;
    dg_world *w = world;
    memset(w, 0, sizeof *w);
    uint32_t x = 2463534242u;
    for (uint32_t i = 0; i < DG_BALLAST; i++) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        w->ballast[i] = (uint8_t)x;
    }
}

static void dg_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    dg_world *w = world;
    w->ticks++;
    for (uint32_t p = 0; p < DG_PLAYERS; p++) {
        for (uint32_t i = 0; i < DG_INPUT; i++) {
            w->ballast[((size_t)w->ticks * 131u + p * 7919u + i) % DG_BALLAST] ^= w->input[p][i];
        }
    }
}

static void dg_copy(void *to, const void *from) { memcpy(to, from, sizeof(dg_world)); }
static uint64_t dg_hash(const void *world) { return purr_hash(world, sizeof(dg_world)); }

static uint32_t dg_pack(const void *world, uint8_t *out, uint32_t capacity)
{
    if (out && capacity >= sizeof(dg_world)) memcpy(out, world, sizeof(dg_world));
    return (uint32_t)sizeof(dg_world);
}

static bool dg_unpack(void *world, const uint8_t *data, uint32_t size)
{
    if (size != sizeof(dg_world)) return false;
    memcpy(world, data, size);
    return true;
}

static uint8_t *dg_pack_delta(const void *world, const void *base, const uint8_t *need, uint32_t need_size, bool assets,
                              uint32_t *size)
{
    (void)base; (void)need; (void)need_size; (void)assets;
    *size = (uint32_t)sizeof(dg_world);
    uint8_t *data = malloc(*size);
    if (data) memcpy(data, world, *size);
    return data;
}

static bool dg_unpack_delta(void *world, const void *base, const uint8_t *data, uint32_t size)
{
    (void)base;
    return dg_unpack(world, data, size);
}

static void dg_joined(void *world, purr_player_id player) { (void)player; ((dg_world *)world)->joined++; }
static void dg_left(void *world, purr_player_id player) { (void)player; ((dg_world *)world)->left++; }

static bool dg_read(const uint8_t *data, uint32_t size, void *input)
{
    if (size != DG_INPUT) return false;
    memcpy(input, data, DG_INPUT);
    return true;
}

static bool dg_read_delta(const uint8_t *data, uint32_t size, const void *previous, void *input)
{
    (void)previous;
    return dg_read(data, size, input);
}

static uint32_t dg_write(const void *input, uint8_t *data, uint32_t capacity)
{
    if (capacity < DG_INPUT) return 0;
    memcpy(data, input, DG_INPUT);
    return DG_INPUT;
}

static void dg_set(void *world, purr_player_id player, const void *input)
{
    const int32_t index = purr_player_index(player);
    if (index >= 0 && (uint32_t)index < DG_PLAYERS) memcpy(((dg_world *)world)->input[index], input, DG_INPUT);
}

// The server's machine's input is its player's, and nothing more
static void dg_set_server(void *world, const void *input) { (void)world; (void)input; }

static void dg_get(const void *world, uint32_t slot, void *input)
{
    if (slot < DG_PLAYERS) memcpy(input, ((const dg_world *)world)->input[slot], DG_INPUT);
    else memset(input, 0, DG_INPUT);
}

#define DG_COMMAND_MOST 400000u // The longest command the game takes
#define DG_BACK_BYTES 20000u     // ...and the one a player comes back in the middle of uploading

static bool dg_check(const uint8_t *data, uint32_t size, uint32_t *channel)
{
    if (!data || size < 2u || size > DG_COMMAND_MOST || data[0] != 0xA5u) return false;
    if (channel) *channel = 0;
    return true;
}

static uint32_t dg_sequence(const void *world, purr_player_id player, uint32_t channel)
{
    const int32_t index = purr_player_index(player);
    return channel == 0 && index >= 0 && (uint32_t)index < DG_PLAYERS ? ((const dg_world *)world)->sequence[index] : 0u;
}

static bool dg_command(void *world, purr_player_id sender, uint32_t channel, uint32_t sequence, const uint8_t *data,
                       uint32_t size)
{
    dg_world *w = world;
    const int32_t player = purr_player_index(sender);
    if (channel != 0 || player < 0 || (uint32_t)player >= DG_PLAYERS || !dg_check(data, size, NULL)
        || sequence != w->sequence[player] + 1u) return false;
    w->sequence[player] = sequence;
    w->count[player]++;
    w->commands[player] = w->commands[player] * 1099511628211ull ^ purr_hash(data, size);
    return true;
}

// A shard message, in the game that takes them (session_datagram_a_dropped_message_half_sent_holds_nothing_up)
static bool dg_receive(void *world, const uint8_t *data, uint32_t size)
{
    dg_world *w = world;
    w->messages++;
    w->message_bytes = w->message_bytes * 1099511628211ull ^ purr_hash(data, size);
    return true;
}

static const purr_game dg_game = {
    .hash = 0xDA7A, .world_size = sizeof(dg_world), .max_players = DG_PLAYERS,
    .input_size = DG_INPUT, .max_input_bytes = DG_INPUT,
    .start = dg_start, .tick = dg_tick, .copy_world = dg_copy, .hash_world = dg_hash,
    .pack_world = dg_pack, .unpack_world = dg_unpack, .pack_delta = dg_pack_delta, .unpack_delta = dg_unpack_delta,
    .player_joined = dg_joined, .player_left = dg_left,
    .read_input = dg_read, .read_input_delta = dg_read_delta, .write_input = dg_write,
    .world_input = dg_get, .set_input = dg_set, .set_server_input = dg_set_server,
    .check_command = dg_check, .command_sequence = dg_sequence, .command = dg_command,
    .host_migration = true,
};

enum { MSG_HELLO = 1, MSG_WELCOME = 2, MSG_CHUNK = 4, MSG_CLIENT = 5, MSG_SERVER = 6, MSG_BYE = 7, MSG_COMMAND = 9,
       MSG_UPLOAD = 10, MSG_DOWNLOAD = 11, MSG_SPARE = 14 };

// A network that carries `limit` bytes a datagram (0: it says nothing, and carries PURR_NET_MTU), over a loopback
// endpoint: it counts what it's handed and what it hands on, and a datagram longer than it carries is lost, as a
// real one loses or refuses it.
typedef struct dg_wire {
    purr_transport inner;
    uint32_t limit;
    uint64_t bytes, chunks, spares; // Offered to the transport before loss, including retries and framing.
    uint32_t sent, over;       // Datagrams it was handed, and those longer than it carries
    uint32_t longest;          // The longest it was handed
    uint32_t received_longest; // ...and the longest that came
    uint32_t with_input; // CLIENTs carrying an input
    uint32_t types[16];        // What it was handed, by its type
    uint32_t got[16];          // ...and what came, by its type
    uint32_t downloads[8];     // ...and the chunks of big commands among it (DOWNLOAD), by the command's number
    uint32_t whole, uploaded;  // Which of dg_sizes' commands it was handed whole (COMMAND), and in chunks (UPLOAD): a bit each
    uint32_t drops;            // The types it loses every datagram of, a bit each, while a test says so
    bool closed;
} dg_wire;

// What every player sends: a command of two bytes, one of 1,000 (whole in a datagram of 1,200, an upload where a
// datagram is 1,023 or less), one of PURR_COMMAND_BYTES (the longest that's ever whole), and one of 5,000 (an upload,
// and a download to everyone).
static const uint32_t dg_sizes[] = {2u, 1000u, PURR_COMMAND_BYTES, 5000u};
#define DG_COMMANDS (uint32_t)(sizeof dg_sizes / sizeof dg_sizes[0])

static uint32_t dg_size_bit(const uint32_t size)
{
    for (uint32_t k = 0; k < DG_COMMANDS; k++) if (dg_sizes[k] == size) return 1u << k;
    return 1u << 31; // No command of this game's
}

static uint8_t dg_wire_type(const void *data, const uint32_t size)
{
    if (size < 4u) return 0u;
    const uint8_t b = ((const uint8_t *)data)[2];
    if (b & 0x80u) return size >= 11u ? (uint8_t)(b & 0x3Fu) : 0u;
    return ((const uint8_t *)data)[3];
}

static void dg_wire_send(void *self, purr_address to, const void *data, uint32_t size)
{
    dg_wire *w = self;
    w->sent++;
    if (size > w->longest) w->longest = size;
    const uint8_t type = dg_wire_type(data, size);
    w->bytes += size;
    if (type == MSG_CHUNK) w->chunks += size;
    if (type == MSG_SPARE) w->spares += size;
    if (type < 16u) w->types[type]++;
    // After the connected header and two times, the top three flag bits encode the input count and delta.
    if (type == MSG_CLIENT && size > 15u && (((const uint8_t *)data)[15] & 0xe0u)) w->with_input++;
    purr_reader r = {data, size, 11u, false}; // Past the connected header and 64-bit session tag
    if (type == MSG_COMMAND) {
        (void)purr_read_varint(&r); // Its sequence
        w->whole |= dg_size_bit(purr_read_varint(&r));
    } else if (type == MSG_UPLOAD) {
        (void)purr_read_varint(&r); // The upload's number, the command's sequence
        (void)purr_read_varint(&r);
        w->uploaded |= dg_size_bit(purr_read_varint(&r));
    }
    if (size > (w->limit ? w->limit : PURR_NET_MTU)) {
        w->over++;
        return;
    }
    if (type < 16u && (w->drops >> type & 1u)) return;
    w->inner.send(w->inner.self, to, data, size);
}

static uint32_t dg_wire_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    dg_wire *w = self;
    const uint32_t size = w->inner.receive(w->inner.self, from, data, capacity);
    if (size > w->received_longest) w->received_longest = size;
    const uint8_t type = dg_wire_type(data, size);
    if (type < 16u) w->got[type]++;
    if (type == MSG_DOWNLOAD) {
        purr_reader r = {data, size, 11u, false}; // Past the connected header and 64-bit session tag
        const uint32_t number = purr_read_varint(&r);
        if (!r.failed && number < 8u) w->downloads[number]++;
    }
    return size;
}

static void dg_wire_close(void *self)
{
    ((dg_wire *)self)->closed = true;
}

static purr_transport dg_wire_on(dg_wire *w, const purr_transport inner, const uint32_t limit)
{
    *w = (dg_wire){.inner = inner, .limit = limit};
    return (purr_transport){.self = w, .send = dg_wire_send, .receive = dg_wire_receive, .close = dg_wire_close,
                            .datagram = limit};
}

static bool dg_ordered(void *self, purr_address to)
{
    (void)self;
    (void)to;
    return true;
}

static void dg_controls(void *user, uint32_t tick, void *input)
{
    const uint32_t value = *(uint32_t *)user;
    memset(input, value == 2u ? (int)(tick % 100u) + 2 : (int)value, DG_INPUT);
}

// Two real joiners in the same game, one sending every tick and one sending changes. Count what each
// hands to the network, including packets that just acknowledge frames.
static void dg_changes(bool dedicated, bool ordered)
{
    purr_loopback *net = purr_loopback_create(715);
    purr_transport wire = purr_loopback_endpoint(net, 1);
    if (ordered) wire.reliable = dg_ordered;
    purr_server *server = NULL;
    purr_session *host = NULL;
    if (dedicated) {
        server = purr_server_create(&(purr_server_desc){.game = &dg_game, .transports = {wire}}, 0);
        PURR_REQUIRE(server);
    } else {
        host = purr_session_create(&(purr_session_desc){.game = &dg_game});
        purr_session_start(host, NULL, 0);
        PURR_REQUIRE(purr_session_open(host, wire));
    }
    purr_session *clients[2];
    dg_wire wires[2];
    uint32_t value = 0;
    for (uint32_t i = 0; i < 2; i++) {
        clients[i] = purr_session_create(&(purr_session_desc){.game = &dg_game, .sample = dg_controls, .user = &value,
                                                            .changes_only = i == 1});
        purr_transport link = dg_wire_on(&wires[i], purr_loopback_endpoint(net, i + 2u), 0);
        if (ordered) link.reliable = dg_ordered;
        purr_session_join(clients[i], link, purr_loopback_address(1), 0);
    }
    enum { JOIN, IDLE, PRESS, CHANGING, RELEASE, TAP, LATE, REJOIN };
    const uint32_t values[] = {0, 0, 1, 2, 0, 0, 1, 0};
    const char *const names[] = {"join", "idle", "press and hold", "rapid changes", "release", "tap", "late", "rejoin"};
    double now = 0;
    uint64_t hashes[256] = {0};
    for (uint32_t phase = 0; phase < sizeof values / sizeof *values; phase++) {
        value = values[phase];
        const uint32_t late_before = purr_session_status_of(clients[1]).client.late_ticks;
        if (phase == LATE) {
            if (ordered) purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.08});
            else wires[1].drops = 1u << MSG_CLIENT;
            PURR_CHECK(purr_session_send_command(clients[1], (const uint8_t[]){0xA5, 1}, 2));
        }
        if (phase == REJOIN) {
            purr_session_leave(clients[1]);
            purr_transport link = dg_wire_on(&wires[1], purr_loopback_endpoint(net, 3), 0);
            if (ordered) link.reliable = dg_ordered;
            purr_session_join(clients[1], link, purr_loopback_address(1), now);
        }
        for (uint32_t i = 0; i < 2; i++) wires[i].sent = wires[i].with_input = 0;
        const bool held = phase == PRESS || phase == RELEASE || phase == TAP;
        uint32_t last_input = 0, refresh = 0;
        for (uint32_t frame = 0; frame < (phase ? 120u : 240u); frame++) {
            now += 1.0 / 60.0;
            purr_loopback_set_time(net, now);
            if (phase == TAP) {
                // Delay feedback by two frames so the press is confirmed after the release was sent.
                value = frame == 0;
                purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.02});
                if (!ordered) wires[1].drops = frame == last_input + 60u ? 1u << MSG_CLIENT : 0;
            }
            if (phase == LATE && frame == 8) wires[1].drops = 0;
            if (server) purr_server_update(server, now);
            else purr_session_update(host, now);
            if (phase == TAP) purr_loopback_set_conditions(net, (purr_net_conditions){0});
            const dg_world *world = server ? purr_server_world(server) : purr_session_server_world(host);
            if (world) hashes[world->ticks % 256u] = dg_hash(world);
            for (uint32_t i = 0; i < 2; i++) {
                const uint32_t before = wires[i].with_input;
                purr_session_update(clients[i], now);
                if (i && held) {
                    const bool sent = wires[i].with_input != before;
                    if (!frame || (phase == TAP && frame <= 3)) PURR_CHECK(sent);
                    // One sample per frame. ACKs during the hold mustn't postpone the refresh.
                    if (sent && frame > last_input + 1u) {
                        PURR_CHECK(frame - last_input == 60u);
                        refresh = frame;
                    }
                    if (sent) last_input = frame;
                }
                if (phase == JOIN || (phase == REJOIN && frame < 40)) continue;
                const purr_client_status status = purr_session_status_of(clients[i]).client;
                const dg_world *verified = purr_session_view(clients[i]).verified;
                PURR_REQUIRE(world && verified && status.state == PURR_SESSION_CONNECTED && status.player.id);
                PURR_CHECK(!status.resyncs && verified->ticks + 15u >= world->ticks);
                PURR_CHECK(dg_hash(verified) == hashes[verified->ticks % 256u]);
                if (phase == TAP) PURR_CHECK(world->input[status.player.id - 1u][0] == (frame == 1));
                // Allow a change to get there, including the lead catching up to a sudden 160 ms round trip.
                if (frame < (phase == LATE && ordered ? 60u : 12u)) continue;
                const uint32_t slot = status.player.id - 1u;
                PURR_CHECK(world->input[slot][0] == (value == 2 ? (world->ticks - 1u) % 100u + 2u : value));
                if (phase == LATE && i == 1) PURR_CHECK(world->count[slot] == 1);
            }
        }
        const purr_client_status guest = purr_session_status_of(clients[1]).client;
        if (phase == LATE) PURR_CHECK(guest.late_ticks > late_before && guest.predicted_tick - guest.verified_tick < 20);
        if (phase == JOIN || phase >= LATE) continue;
        if (held) PURR_CHECK(refresh);
        if (phase == TAP) {
            // The first refresh was lost on datagrams. Keep sending through the late feedback.
            PURR_CHECK(guest.late_ticks == (ordered ? 0u : 1u));
            PURR_CHECK(last_input >= refresh + (ordered ? 2u : 3u));
        } else PURR_CHECK(!guest.late_ticks);
        printf("    %s %s %s: packets %u -> %u, with input %u -> %u\n", dedicated ? "dedicated" : "hosted",
               ordered ? "reliable" : "datagrams", names[phase], wires[0].sent, wires[1].sent, wires[0].with_input, wires[1].with_input);
        PURR_CHECK(wires[0].with_input >= 110);
        if (value == 2) PURR_CHECK(wires[1].with_input >= 110);
        else PURR_CHECK(wires[1].sent < 90 && wires[1].with_input < 20);
    }
    for (uint32_t i = 0; i < 2; i++) purr_session_destroy(clients[i]);
    if (server) purr_server_destroy(server);
    if (host) purr_session_destroy(host);
    purr_loopback_destroy(net);
}

PURR_TEST(session_changes_only_on_player_hosted_and_dedicated_connections)
{
    dg_changes(false, false);
    dg_changes(false, true);
    dg_changes(true, false);
    dg_changes(true, true);
}

// A match: its host on a network that carries `host_limit`, three players each on one that carries its own.
typedef struct dg_match {
    purr_loopback *net;
    purr_session *sessions[DG_PLAYERS];
    dg_wire wires[DG_PLAYERS];
    uint32_t users[DG_PLAYERS];
    double now, step, host_paused_until;
    // The host's world's hash after each of its last ticks, which every player's confirmed world is checked by
    uint64_t hashes[1024];
    uint32_t hashed[1024]; // ...and the tick each is of
    uint32_t agreed[DG_PLAYERS], differed;
    uint32_t first_difference, last_agreed[DG_PLAYERS];
    uint32_t unique_checks, host_index;
    uint64_t pinned; // The host's world's hash after DG_PINNED ticks
} dg_match;

// A player's input for a tick: nothing while the match gathers, then bytes of its own for every tick
static void dg_sample(void *user, uint32_t tick, void *input)
{
    const uint32_t player = *(const uint32_t *)user;
    uint8_t *bytes = input;
    memset(bytes, 0, DG_INPUT);
    if (tick < DG_QUIET) return;
    uint32_t x = tick * 2654435761u ^ (player + 1u) * 40503u;
    for (uint32_t i = 0; i < DG_INPUT; i++) {
        x = x * 1664525u + 1013904223u;
        bytes[i] = (uint8_t)(x >> 24);
    }
}

static void dg_run(dg_match *m, const double seconds)
{
    const double until = m->now + seconds;
    while (m->now < until) {
        m->now += m->step;
        purr_loopback_set_time(m->net, m->now);
        for (uint32_t i = 0; i < DG_PLAYERS; i++) {
            if (m->sessions[i] && (i || m->now >= m->host_paused_until)) purr_session_update(m->sessions[i], m->now);
        }
        purr_session *server = m->sessions[m->host_index];
        const dg_world *host = server ? purr_session_server_world(server) : NULL;
        if (host) {
            m->hashes[host->ticks % 1024u] = dg_hash(host);
            m->hashed[host->ticks % 1024u] = host->ticks;
            if (host->ticks == DG_PINNED) m->pinned = dg_hash(host);
        }
        for (uint32_t i = 0; host && i < DG_PLAYERS; i++) {
            if (i == m->host_index || !m->sessions[i]) continue;
            const dg_world *verified = purr_session_view(m->sessions[i]).verified;
            if (!verified || purr_session_status_of(m->sessions[i]).client.state != PURR_SESSION_CONNECTED) continue;
            if (m->hashed[verified->ticks % 1024u] != verified->ticks) continue; // A tick the host's hash wasn't kept of
            if (dg_hash(verified) == m->hashes[verified->ticks % 1024u]) {
                m->agreed[i]++;
                if (m->last_agreed[i] != verified->ticks) m->unique_checks++;
                m->last_agreed[i] = verified->ticks;
            } else {
                if (!m->differed) m->first_difference = verified->ticks;
                m->differed++;
            }
        }
    }
}

static void dg_active_sample(void *user, uint32_t tick, void *input)
{
    dg_sample(user, tick + DG_QUIET, input);
}

static void dg_open_seeded(dg_match *m, const uint32_t host_limit, const uint32_t limits[3],
                           const purr_net_conditions conditions, uint32_t seed, uint32_t rate, uint32_t fps)
{
    memset(m, 0, sizeof *m);
    m->step = 1.0 / fps;
    m->net = purr_loopback_create(seed);
    purr_loopback_set_conditions(m->net, conditions);
    for (uint32_t i = 0; i < DG_PLAYERS; i++) {
        m->users[i] = i;
        m->sessions[i] = purr_session_create(&(purr_session_desc){
            .game = &dg_game, .sample = rate ? dg_active_sample : dg_sample, .user = &m->users[i],
            .tick_rate = rate, .seed = rate ? seed : 0});
    }
    purr_session_start(m->sessions[0], NULL, 0);
    PURR_CHECK(purr_session_open(m->sessions[0], dg_wire_on(&m->wires[0], purr_loopback_endpoint(m->net, 1), host_limit)));
    for (uint32_t i = 1; i < DG_PLAYERS; i++) {
        purr_session_join(m->sessions[i], dg_wire_on(&m->wires[i], purr_loopback_endpoint(m->net, i + 1u), limits[i - 1u]),
                          purr_loopback_address(1), 0);
    }
}

static void dg_open(dg_match *m, const uint32_t host_limit, const uint32_t limits[3], const purr_net_conditions conditions)
{
    dg_open_seeded(m, host_limit, limits, conditions, 90210, 0, 120);
}

static void dg_close(dg_match *m)
{
    for (uint32_t i = 0; i < DG_PLAYERS; i++) {
        if (m->sessions[i]) purr_session_destroy(m->sessions[i]);
    }
    purr_loopback_destroy(m->net);
}

static uint32_t dg_least(const uint32_t a, const uint32_t b)
{
    const uint32_t x = a ? a : PURR_NET_MTU, y = b ? b : PURR_NET_MTU;
    return x < y ? x : y;
}

// Player `p`'s commands, and the match until the host's world has run them all (`seconds` at most). One player at
// a time here, which is how the pinned world was made; every player's big commands in one frame are dg_together's.
static bool dg_commands(dg_match *m, const uint32_t p, const double seconds)
{
    for (uint32_t k = 0; k < DG_COMMANDS; k++) {
        uint8_t *data = malloc(dg_sizes[k]);
        if (!data) return false;
        for (uint32_t i = 0; i < dg_sizes[k]; i++) data[i] = (uint8_t)(i * 31u + p * 7u + k);
        data[0] = 0xA5u;
        const bool taken = purr_session_send_command(m->sessions[p], data, dg_sizes[k]);
        free(data);
        if (!taken) return false;
    }
    const uint32_t slot = purr_session_status_of(m->sessions[p]).client.player.id - 1u;
    const double until = m->now + seconds;
    while (m->now < until) {
        const dg_world *host = purr_session_server_world(m->sessions[0]);
        if (host && slot < DG_PLAYERS && host->sequence[slot] == DG_COMMANDS) return true;
        dg_run(m, 1.0 / 120.0);
    }
    return false;
}

// What a player's commands leave in the world, whatever tick each ran in
static uint64_t dg_commands_of(const uint32_t p)
{
    uint64_t folded = 0;
    for (uint32_t k = 0; k < DG_COMMANDS; k++) {
        uint8_t *data = malloc(dg_sizes[k]);
        if (!data) return 0;
        for (uint32_t i = 0; i < dg_sizes[k]; i++) data[i] = (uint8_t)(i * 31u + p * 7u + k);
        data[0] = 0xA5u;
        folded = folded * 1099511628211ull ^ purr_hash(data, dg_sizes[k]);
        free(data);
    }
    return folded;
}

// The whole of a match at these limits: everyone joins, sends commands, and plays; nothing longer than a network
// carries is handed to it, every connection uses what it has, every player's confirmed worlds are the host's, and
// the commands all ran once. Its world after DG_PINNED ticks is returned in `pinned`.
static void dg_play(const uint32_t host_limit, const uint32_t limits[3], const purr_net_conditions conditions,
                    uint64_t *pinned)
{
    dg_match *m = malloc(sizeof *m);
    PURR_REQUIRE(m);
    dg_open(m, host_limit, limits, conditions);
    dg_run(m, 1.5);
    for (uint32_t i = 0; i < DG_PLAYERS; i++) {
        PURR_REQUIRE(purr_session_status_of(m->sessions[i]).client.state == PURR_SESSION_CONNECTED);
    }
    for (uint32_t p = 0; p < DG_PLAYERS; p++) PURR_CHECK(dg_commands(m, p, conditions.loss > 0.0 ? 20.0 : 1.0));
    // ...and on to the tick the run is compared by, and a second past it
    while (m->pinned == 0 && m->now < 60.0) dg_run(m, 0.1);
    dg_run(m, 1.0);
    const dg_world *world = purr_session_server_world(m->sessions[0]);
    PURR_REQUIRE(world);
    PURR_CHECK(world->ticks > DG_PINNED && world->joined == DG_PLAYERS);
    for (uint32_t p = 0; p < DG_PLAYERS; p++) {
        const uint32_t slot = purr_session_status_of(m->sessions[p]).client.player.id - 1u;
        PURR_REQUIRE(slot < DG_PLAYERS);
        PURR_CHECK(world->sequence[slot] == DG_COMMANDS && world->count[slot] == DG_COMMANDS);
        PURR_CHECK(world->commands[slot] == dg_commands_of(p));
    }
    PURR_CHECK(m->differed == 0);
    for (uint32_t i = 1; i < DG_PLAYERS; i++) {
        const uint32_t limit = dg_least(host_limit, limits[i - 1u]);
        const dg_wire *w = &m->wires[i];
        PURR_CHECK(m->agreed[i] > 100u);
        PURR_CHECK(purr_session_status_of(m->sessions[i]).client.resyncs == 0 && purr_session_status_of(m->sessions[i]).client.world_resends == 0);
        // Nothing longer than the connection's limit either way, and what goes in parts fills it: a chunk's
        // datagram is its 21 bytes and a part (the limit less 200), a tick's pieces take what a SERVER has left
        PURR_CHECK(w->over == 0 && w->longest <= limit && w->received_longest <= limit);
        PURR_CHECK(w->received_longest >= limit - 179u);
        PURR_CHECK(w->longest >= limit - 200u); // Its upload's chunks
        // A command goes whole in a datagram that has room for it (its 32 bytes and the command, PURR_COMMAND_BYTES
        // at most), and in an upload's chunks where it hasn't: never both, and never one over the limit
        uint32_t whole = 0, uploaded = 0;
        for (uint32_t k = 0; k < DG_COMMANDS; k++) {
            if (dg_sizes[k] <= PURR_COMMAND_BYTES && dg_sizes[k] + 32u <= limit) whole |= 1u << k;
            else uploaded |= 1u << k;
        }
        PURR_CHECK(w->whole == whole && w->uploaded == uploaded);
    }
    // The host's network carried no datagram longer than it says to anyone
    PURR_CHECK(m->wires[0].over == 0 && m->wires[0].longest <= (host_limit ? host_limit : PURR_NET_MTU));
    if (pinned) *pinned = m->pinned;
    dg_close(m);
    free(m);
}

PURR_TEST(session_datagram_a_match_keeps_to_what_each_network_carries)
{
    const purr_net_conditions none = {0};
    uint64_t whole = 0, udp = 0, least = 0, mixed = 0, host = 0;
    dg_play(0, (const uint32_t[3]){0, 0, 0}, none, &whole);
    dg_play(1023u, (const uint32_t[3]){1023u, 1023u, 1023u}, none, &udp);
    dg_play(PURR_NET_MTU_LEAST, (const uint32_t[3]){PURR_NET_MTU_LEAST, PURR_NET_MTU_LEAST, PURR_NET_MTU_LEAST}, none, &least);
    // Each connection by the lesser of its two ends': one host, three networks (1,040 has room for a command of
    // 1,000 bytes whole and none for one of 1,024)
    dg_play(0, (const uint32_t[3]){1040u, 1023u, PURR_NET_MTU_LEAST}, none, &mixed);
    dg_play(900u, (const uint32_t[3]){0, 1023u, PURR_NET_MTU_LEAST}, none, &host);
    // The match is the same match whatever carried it: the world after the same ticks of the same inputs
    PURR_CHECK(whole != 0);
    PURR_CHECK(udp == whole && least == whole && mixed == whole && host == whole);
}

PURR_TEST(session_datagram_a_lossy_network_of_any_size_loses_no_tick_and_no_command)
{
    const purr_net_conditions bad = {.latency = 0.04, .jitter = 0.03, .loss = 0.1};
    dg_play(1023u, (const uint32_t[3]){1023u, 1023u, 1023u}, bad, NULL);
    dg_play(0, (const uint32_t[3]){PURR_NET_MTU_LEAST, 1023u, 0}, bad, NULL);
}

// A big command that is player `p`'s `round`th: `size` bytes of its own
static uint8_t *dg_big(const uint32_t p, const uint32_t round, const uint32_t size)
{
    uint8_t *data = malloc(size);
    if (!data) return NULL;
    for (uint32_t i = 0; i < size; i++) data[i] = (uint8_t)(i * 31u + p * 7u + round * 13u + 1u);
    data[0] = 0xA5u;
    return data;
}

// Whether the confirmed world of each of the first `players` machines has run `counts[p]` commands of every player
// `p`, and is within two seconds of ticks of the host's. A command the host ran in a tick that names a download a
// player doesn't have leaves that player's confirmed world at the tick before it, with nothing on its way: the
// host's world alone doesn't show it.
static bool dg_everyone_ran(dg_match *m, const uint32_t slots[DG_PLAYERS], const uint32_t players,
                            const uint32_t counts[DG_PLAYERS])
{
    const dg_world *host = purr_session_server_world(m->sessions[0]);
    if (!host) return false;
    for (uint32_t i = 1; i < players; i++) {
        const dg_world *verified = purr_session_view(m->sessions[i]).verified;
        if (!verified || verified->ticks + 120u < host->ticks) return false;
        for (uint32_t p = 0; p < DG_PLAYERS; p++) {
            if (verified->count[slots[p]] != counts[p] || verified->sequence[slots[p]] != counts[p]) return false;
        }
    }
    return true;
}

// Every player's big command in the same frame, `rounds` of them each: all published at once, each a download to
// the three others, each player told its own among them. Every one runs, each player's in the order it was sent,
// on the host and on every player's machine, every player's confirmed worlds are the host's, and nobody is sent
// the world again.
static void dg_together(const uint32_t limit, const purr_net_conditions conditions, const uint32_t rounds, const double seconds)
{
    dg_match *m = malloc(sizeof *m);
    PURR_REQUIRE(m);
    dg_open(m, limit, (const uint32_t[3]){limit, limit, limit}, conditions);
    dg_run(m, conditions.loss > 0.0 ? 3.0 : 1.5);
    uint32_t slots[DG_PLAYERS];
    for (uint32_t p = 0; p < DG_PLAYERS; p++) {
        PURR_REQUIRE(purr_session_status_of(m->sessions[p]).client.state == PURR_SESSION_CONNECTED);
        slots[p] = purr_session_status_of(m->sessions[p]).client.player.id - 1u;
        PURR_REQUIRE(slots[p] < DG_PLAYERS);
    }
    uint64_t expected[DG_PLAYERS] = {0};
    for (uint32_t round = 0; round < rounds; round++) {
        for (uint32_t p = 0; p < DG_PLAYERS; p++) {
            uint8_t *data = dg_big(p, round, 5000u);
            PURR_REQUIRE(data);
            PURR_CHECK(purr_session_send_command(m->sessions[p], data, 5000u));
            expected[p] = expected[p] * 1099511628211ull ^ purr_hash(data, 5000u);
            free(data);
        }
    }
    const double until = m->now + seconds;
    uint32_t ran = 0;
    while (m->now < until && ran < DG_PLAYERS * rounds) {
        dg_run(m, 1.0 / 120.0);
        const dg_world *host = purr_session_server_world(m->sessions[0]);
        ran = 0;
        for (uint32_t p = 0; host && p < DG_PLAYERS; p++) ran += host->count[slots[p]];
    }
    PURR_CHECK(ran == DG_PLAYERS * rounds); // Before the players' downloads went in the order of their numbers: 1 of 4
    dg_run(m, 2.0);
    const dg_world *world = purr_session_server_world(m->sessions[0]);
    PURR_REQUIRE(world);
    for (uint32_t p = 0; p < DG_PLAYERS; p++) {
        PURR_CHECK(world->sequence[slots[p]] == rounds && world->count[slots[p]] == rounds);
        PURR_CHECK(world->commands[slots[p]] == expected[p]);
    }
    PURR_CHECK(dg_everyone_ran(m, slots, DG_PLAYERS, (const uint32_t[DG_PLAYERS]){rounds, rounds, rounds, rounds}));
    PURR_CHECK(m->differed == 0);
    for (uint32_t i = 1; i < DG_PLAYERS; i++) {
        PURR_CHECK(m->agreed[i] > 100u);
        PURR_CHECK(purr_session_status_of(m->sessions[i]).client.resyncs == 0 && purr_session_status_of(m->sessions[i]).client.world_resends == 0);
        PURR_CHECK(purr_session_status_of(m->sessions[i]).client.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(m->wires[i].over == 0); // Nothing longer than its network carries, either way
        // Where nothing is lost, each of the others' commands came down to it once, chunk by chunk, and its own
        // never did: it kept the bytes, and was told the number
        if (conditions.loss == 0.0) {
            const uint32_t part = (limit ? limit : PURR_NET_MTU) - 200u;
            PURR_CHECK(m->wires[i].got[MSG_DOWNLOAD] == (DG_PLAYERS - 1u) * rounds * ((5000u + part - 1u) / part));
        }
    }
    dg_close(m);
    free(m);
}

PURR_TEST(session_datagram_big_commands_of_every_player_at_once_all_run)
{
    const purr_net_conditions none = {0};
    dg_together(0, none, 1u, 20.0);
    dg_together(1023u, none, 1u, 20.0);
    dg_together(PURR_NET_MTU_LEAST, none, 1u, 20.0);
    // Three each: twelve published at once, every player's next waiting for its last to have a number
    dg_together(0, none, 3u, 30.0);
}

PURR_TEST(session_datagram_big_commands_of_every_player_at_once_all_run_on_a_lossy_network)
{
    const purr_net_conditions bad = {.latency = 0.04, .jitter = 0.03, .loss = 0.1};
    dg_together(0, bad, 1u, 60.0);
    dg_together(PURR_NET_MTU_LEAST, bad, 2u, 90.0);
}

// Runs the match until the host's world has run `counts[p]` commands of every player `p`, `seconds` at most
static bool dg_until_ran(dg_match *m, const uint32_t slots[DG_PLAYERS], const uint32_t counts[DG_PLAYERS], const double seconds)
{
    const double until = m->now + seconds;
    for (;;) {
        const dg_world *host = purr_session_server_world(m->sessions[0]);
        bool ran = host != NULL;
        for (uint32_t p = 0; ran && p < DG_PLAYERS; p++) ran = host->count[slots[p]] == counts[p];
        if (ran) return true;
        if (m->now >= until) return false;
        dg_run(m, 1.0 / 120.0);
    }
}

// Player `p`'s big command of `size` bytes, its `round`th, sent now: its hash, or 0 where it wasn't taken
static uint64_t dg_send_big(dg_match *m, const uint32_t p, const uint32_t round, const uint32_t size)
{
    uint8_t *data = dg_big(p, round, size);
    if (!data) return 0;
    const bool taken = purr_session_send_command(m->sessions[p], data, size);
    const uint64_t hash = purr_hash(data, size);
    free(data);
    return taken ? hash : 0;
}

// A player whose big command is on its way down to the others leaves before the command is in a tick, so nobody can
// need it any more. The player who has a part of it gets the rest: it says which chunks it has in every CLIENT, in
// the place of the number it has whole, until it has them all. A player it hadn't begun for never gets a chunk of
// it. And the big commands sent after it reach everyone and run, the first of them told to its sender while the
// rest of the dead one is still coming. A player whose CLIENTs are lost acknowledges nothing, which is how the
// test holds one player at the command before the leaver's and keeps the leaver's on its way to the other.
PURR_TEST(session_datagram_a_leavers_half_sent_command_holds_nobody_up)
{
    dg_match *m = malloc(sizeof *m);
    PURR_REQUIRE(m);
    const purr_net_conditions none = {0};
    dg_open(m, 0, (const uint32_t[3]){0, 0, 0}, none);
    dg_run(m, 1.5);
    uint32_t slots[DG_PLAYERS];
    for (uint32_t p = 0; p < DG_PLAYERS; p++) {
        PURR_REQUIRE(purr_session_status_of(m->sessions[p]).client.state == PURR_SESSION_CONNECTED);
        slots[p] = purr_session_status_of(m->sessions[p]).client.player.id - 1u;
        PURR_REQUIRE(slots[p] < DG_PLAYERS);
    }
    // The host's player's command is number 1, which player 2 gets and never says it has: the host goes on
    // sending it number 1, and begins nothing after it
    m->wires[2].drops = 1u << MSG_CLIENT;
    uint64_t expected[3] = {0};
    expected[0] = dg_send_big(m, 0u, 0u, 5000u);
    PURR_CHECK(expected[0] != 0);
    for (uint32_t frame = 0; frame < 1200u && m->wires[1].downloads[1] == 0; frame++) dg_run(m, 1.0 / 120.0);
    PURR_REQUIRE(m->wires[1].downloads[1] > 0);
    // Player 3's is number 2, of 100 chunks, sixteen an update. It leaves once player 1 has the first of them, and
    // player 1 acknowledges nothing from there, so the rest stays on its way to it.
    PURR_CHECK(dg_send_big(m, 3u, 0u, 100000u) != 0);
    for (uint32_t frame = 0; frame < 1200u && m->wires[1].downloads[2] == 0; frame++) dg_run(m, 1.0 / 120.0);
    PURR_CHECK(m->wires[1].downloads[2] > 0 && m->wires[1].downloads[2] < 100u); // Some of it, and not all
    PURR_CHECK(m->wires[2].downloads[1] > 0 && m->wires[2].downloads[2] == 0);
    m->wires[1].drops = 1u << MSG_CLIENT;
    purr_session_leave(m->sessions[3]);
    // Player 1's own in the same frame: the lowest it needs of those that can still run, so it is told its number
    // at once and has it whole, while all it can say is the chunks it has of the dead one
    expected[1] = dg_send_big(m, 1u, 1u, 5000u);
    PURR_CHECK(expected[1] != 0);
    dg_run(m, 0.25);
    const dg_world *world = purr_session_server_world(m->sessions[0]);
    PURR_REQUIRE(world);
    PURR_CHECK(world->left == 1 && world->count[slots[0]] == 0 && world->count[slots[1]] == 0);
    // Player 2 is heard again: it has number 1, and the dead one, still on its way to player 1, isn't begun for it
    m->wires[2].drops = 0;
    dg_run(m, 0.5);
    PURR_CHECK(m->wires[2].downloads[2] == 0);
    // ...and player 1: the rest of the dead one comes, then it says its own whole, and both commands run
    m->wires[1].drops = 0;
    PURR_CHECK(dg_until_ran(m, slots, (const uint32_t[DG_PLAYERS]){1u, 1u, 0u, 0u}, 10.0)); // Before a download begun was always finished: neither
    // The others' after it reach player 1 too, now that the dead one is out of its way
    const uint64_t second = dg_send_big(m, 0u, 1u, 5000u);
    expected[0] = expected[0] * 1099511628211ull ^ second;
    expected[2] = dg_send_big(m, 2u, 1u, 5000u);
    PURR_CHECK(second != 0 && expected[2] != 0);
    PURR_CHECK(dg_until_ran(m, slots, (const uint32_t[DG_PLAYERS]){2u, 1u, 1u, 0u}, 10.0));
    dg_run(m, 1.0);
    world = purr_session_server_world(m->sessions[0]);
    PURR_REQUIRE(world);
    PURR_CHECK(world->left == 1 && world->count[slots[3]] == 0); // It left, and its command was never in a tick
    PURR_CHECK(world->commands[slots[0]] == expected[0]);
    PURR_CHECK(world->commands[slots[1]] == expected[1] && world->commands[slots[2]] == expected[2]);
    PURR_CHECK(dg_everyone_ran(m, slots, 3u, (const uint32_t[DG_PLAYERS]){2u, 1u, 1u, 0u}));
    // All of the dead one came to the player it was on its way to (some of it again, while it said nothing), and
    // none of it to the other
    PURR_CHECK(m->wires[1].downloads[2] >= 100u);
    PURR_CHECK(m->wires[2].downloads[2] == 0);
    PURR_CHECK(m->differed == 0);
    for (uint32_t i = 1; i < 3u; i++) {
        PURR_CHECK(purr_session_status_of(m->sessions[i]).client.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(purr_session_status_of(m->sessions[i]).client.resyncs == 0 && purr_session_status_of(m->sessions[i]).client.world_resends == 0);
    }
    dg_close(m);
    free(m);
}

// A player who leaves and joins again is another client at the same place in the match, and has none of the big
// commands that were on their way, whatever the client before it had said it had; its uploads count from one again.
// It is sent the command in flight from its first chunk and runs it with everyone, and its next big command, which
// is its first as it counts and the place's second, is taken and runs. `bye`: whether its goodbye reaches the host;
// where it doesn't, the host still has the connection when the HELLO comes, which takes the connection over.
// `size`: the command in flight, which it had whole (5,000 bytes) or a part of (400,000) when it left.
static void dg_comes_back(const bool bye, const uint32_t size)
{
    dg_match *m = malloc(sizeof *m);
    PURR_REQUIRE(m);
    const purr_net_conditions none = {0};
    dg_open(m, 0, (const uint32_t[3]){0, 0, 0}, none);
    dg_run(m, 1.5);
    uint32_t slots[DG_PLAYERS];
    for (uint32_t p = 0; p < DG_PLAYERS; p++) {
        PURR_REQUIRE(purr_session_status_of(m->sessions[p]).client.state == PURR_SESSION_CONNECTED);
        slots[p] = purr_session_status_of(m->sessions[p]).client.player.id - 1u;
        PURR_REQUIRE(slots[p] < DG_PLAYERS);
    }
    // Its own big command first, which runs: the host has had this player's upload number 1 whole (download 1)
    uint64_t own = dg_send_big(m, 3u, 0u, 5000u);
    PURR_CHECK(own != 0);
    PURR_REQUIRE(dg_until_ran(m, slots, (const uint32_t[DG_PLAYERS]){0u, 0u, 0u, 1u}, 5.0));
    dg_run(m, 0.5);
    // Player 1 acknowledges nothing from here, so the command in flight (download 2) is in no tick while that's so
    m->wires[1].drops = 1u << MSG_CLIENT;
    const uint64_t flight = dg_send_big(m, 2u, 0u, size);
    PURR_CHECK(flight != 0);
    const uint32_t chunks = (size + 999u) / 1000u;
    if (chunks > 16u) {
        for (uint32_t frame = 0; frame < 600u && m->wires[3].downloads[2] == 0; frame++) dg_run(m, 1.0 / 120.0);
        PURR_CHECK(m->wires[3].downloads[2] > 0 && m->wires[3].downloads[2] < chunks); // A part of it
    } else {
        dg_run(m, 0.5);
        PURR_CHECK(m->wires[3].downloads[2] == chunks); // All of it, and it said so
    }
    PURR_CHECK(((const dg_world *)purr_session_server_world(m->sessions[0]))->count[slots[2]] == 0);
    if (!bye) m->wires[3].drops = 1u << MSG_BYE;
    purr_session_leave(m->sessions[3]);
    dg_run(m, 0.1);
    purr_session_join(m->sessions[3], dg_wire_on(&m->wires[3], purr_loopback_endpoint(m->net, 4u), 0),
                      purr_loopback_address(1), m->now);
    dg_run(m, 1.0);
    PURR_REQUIRE(purr_session_status_of(m->sessions[3]).client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_session_status_of(m->sessions[3]).client.player.id - 1u == slots[3]); // The same player
    m->wires[1].drops = 0;
    const uint64_t next = dg_send_big(m, 3u, 1u, 5000u);
    PURR_CHECK(next != 0);
    own = own * 1099511628211ull ^ next;
    PURR_CHECK(dg_until_ran(m, slots, (const uint32_t[DG_PLAYERS]){0u, 0u, 1u, 2u}, 15.0));
    dg_run(m, 3.0);
    const dg_world *world = purr_session_server_world(m->sessions[0]);
    PURR_REQUIRE(world);
    PURR_CHECK(world->commands[slots[2]] == flight && world->commands[slots[3]] == own);
    // Every machine ran both, the one that came back too: left with a command it was never sent, its confirmed
    // world stops at the tick that names it, until it is four seconds behind and is sent the world again
    PURR_CHECK(dg_everyone_ran(m, slots, DG_PLAYERS, (const uint32_t[DG_PLAYERS]){0u, 0u, 1u, 2u}));
    PURR_CHECK(m->wires[3].downloads[2] >= chunks); // The command in flight, to the client that came back: all of it
    PURR_CHECK(m->differed == 0);
    for (uint32_t i = 1; i < DG_PLAYERS; i++) {
        PURR_CHECK(purr_session_status_of(m->sessions[i]).client.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(purr_session_status_of(m->sessions[i]).client.resyncs == 0 && purr_session_status_of(m->sessions[i]).client.world_resends == 0);
    }
    dg_close(m);
    free(m);
}

PURR_TEST(session_datagram_a_player_who_comes_back_is_sent_the_big_commands_in_flight)
{
    dg_comes_back(true, 5000u);
    dg_comes_back(true, 400000u);
}

PURR_TEST(session_datagram_a_player_back_before_its_goodbye_came_starts_its_big_commands_over)
{
    dg_comes_back(false, 5000u);
    dg_comes_back(false, 400000u);
}

// A shard message too big for a tick's frame goes down to every player as a big command does, and a sharded world
// that reloads drops those still waiting (purr_server_drop_injected), one half sent among them. The player who has
// a part of it gets the rest, as of a leaver's command, and the messages handed after it are taken by everyone.
PURR_TEST(session_datagram_a_dropped_message_half_sent_holds_nothing_up)
{
    const purr_shard_game shards = {.receive = dg_receive};
    purr_game game = dg_game;
    game.shards = &shards;
    purr_loopback *net = purr_loopback_create(60606);
    dg_wire wires[2];
    uint32_t users[2] = {0, 1};
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &game,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    purr_client *clients[2];
    for (uint32_t p = 0; p < 2u; p++) {
        clients[p] = purr_client_create(&(purr_client_desc){.game = &game,
            .transport = dg_wire_on(&wires[p], purr_loopback_endpoint(net, p + 2u), 0), .server = purr_loopback_address(1),
            .lead = 2, .sample = dg_sample, .user = &users[p]}, 0);
    }
    PURR_REQUIRE(net && server && clients[0] && clients[1]);
    double now = 0;
#define DG_STEP() do { \
        now += 1.0 / 120.0; \
        purr_loopback_set_time(net, now); \
        for (uint32_t p = 0; p < 2u; p++) purr_client_update(clients[p], now); \
        purr_server_update(server, now); \
    } while (0)
    for (uint32_t i = 0; i < 180u; i++) DG_STEP();
    PURR_REQUIRE(purr_client_status_of(clients[0]).state == PURR_SESSION_CONNECTED);
    PURR_REQUIRE(purr_client_status_of(clients[1]).state == PURR_SESSION_CONNECTED);
    // A message of 100 chunks, of a kind of its own (its first byte), which is dropped once the players have the
    // first of it
    uint8_t *big = dg_big(0u, 0u, 100000u);
    PURR_REQUIRE(big);
    big[0] = 0x21u;
    PURR_CHECK(purr_server_inject(server, big, 100000u));
    free(big);
    for (uint32_t frame = 0; frame < 600u && wires[0].downloads[1] == 0; frame++) DG_STEP();
    PURR_CHECK(wires[0].downloads[1] > 0 && wires[0].downloads[1] < 100u);
    PURR_CHECK(purr_server_drop_injected(server, 0x21u) == 1u);
    // ...and two after it, of another kind: one that goes down the same way, one that fits its tick's frame
    uint8_t *after = dg_big(0u, 1u, 5000u);
    PURR_REQUIRE(after);
    after[0] = 0x22u;
    PURR_CHECK(purr_server_inject(server, after, 5000u));
    PURR_CHECK(purr_server_inject(server, after, 3u));
    uint64_t expected = purr_hash(after, 5000u);
    expected = expected * 1099511628211ull ^ purr_hash(after, 3u);
    free(after);
    for (uint32_t frame = 0; frame < 1200u && ((const dg_world *)purr_server_world(server))->messages < 2u; frame++) DG_STEP();
    for (uint32_t i = 0; i < 120u; i++) DG_STEP();
    const dg_world *world = purr_server_world(server);
    PURR_CHECK(world->messages == 2u && world->message_bytes == expected); // Before a download begun was always finished: none
    for (uint32_t p = 0; p < 2u; p++) {
        const dg_world *verified = purr_client_verified_world(clients[p]);
        PURR_REQUIRE(verified);
        PURR_CHECK(verified->messages == 2u && verified->message_bytes == expected);
        PURR_CHECK(verified->ticks + 120u >= world->ticks);
        PURR_CHECK(wires[p].downloads[1] == 100u); // The rest of the dropped one came all the same
        PURR_CHECK(purr_client_status_of(clients[p]).state == PURR_SESSION_CONNECTED);
        PURR_CHECK(purr_client_status_of(clients[p]).resyncs == 0 && purr_client_status_of(clients[p]).world_resends == 0);
    }
#undef DG_STEP
    for (uint32_t p = 0; p < 2u; p++) purr_client_destroy(clients[p]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

// A player's own big command is whole on its machine from the moment the server says its number: the bytes it kept,
// noted under that number, with no list of chunks. A server that never hears the player say so sends the command
// down to it like anyone's, once the player's next upload has taken its place as the player's last: chunks of a
// command the machine has whole, which it leaves alone (it read the list that isn't there). Here every CLIENT of
// player 1 is lost for a moment, which is all it takes; then both its commands run.
PURR_TEST(session_datagram_chunks_of_a_command_a_player_has_whole_are_left_alone)
{
    dg_match *m = malloc(sizeof *m);
    PURR_REQUIRE(m);
    const purr_net_conditions none = {0};
    dg_open(m, 0, (const uint32_t[3]){0, 0, 0}, none);
    dg_run(m, 1.5);
    uint32_t slots[DG_PLAYERS];
    for (uint32_t p = 0; p < DG_PLAYERS; p++) {
        PURR_REQUIRE(purr_session_status_of(m->sessions[p]).client.state == PURR_SESSION_CONNECTED);
        slots[p] = purr_session_status_of(m->sessions[p]).client.player.id - 1u;
        PURR_REQUIRE(slots[p] < DG_PLAYERS);
    }
    const uint32_t slot = slots[1];
    uint64_t expected = 0;
    m->wires[1].drops = 1u << MSG_CLIENT;
    const uint32_t before = m->wires[1].got[MSG_DOWNLOAD];
    for (uint32_t round = 0; round < 2u; round++) {
        uint8_t *data = dg_big(1u, round, 5000u);
        PURR_REQUIRE(data);
        PURR_CHECK(purr_session_send_command(m->sessions[1], data, 5000u));
        expected = expected * 1099511628211ull ^ purr_hash(data, 5000u);
        free(data);
    }
    dg_run(m, 0.5);
    // Its first command came back down to it: five chunks at the least, of the command it has whole
    PURR_CHECK(m->wires[1].got[MSG_DOWNLOAD] - before >= 5u);
    const dg_world *world = purr_session_server_world(m->sessions[0]);
    PURR_REQUIRE(world);
    PURR_CHECK(world->count[slot] == 0); // Neither ran: the server waits for the player to say it has its own
    m->wires[1].drops = 0;
    const double until = m->now + 10.0;
    while (m->now < until && (!world || world->count[slot] < 2u)) {
        dg_run(m, 1.0 / 120.0);
        world = purr_session_server_world(m->sessions[0]);
    }
    dg_run(m, 1.0);
    world = purr_session_server_world(m->sessions[0]);
    PURR_REQUIRE(world);
    PURR_CHECK(world->sequence[slot] == 2u && world->count[slot] == 2u && world->commands[slot] == expected);
    PURR_CHECK(dg_everyone_ran(m, slots, DG_PLAYERS, (const uint32_t[DG_PLAYERS]){0u, 2u, 0u, 0u}));
    PURR_CHECK(m->differed == 0);
    for (uint32_t i = 1; i < DG_PLAYERS; i++) {
        PURR_CHECK(purr_session_status_of(m->sessions[i]).client.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(purr_session_status_of(m->sessions[i]).client.resyncs == 0 && purr_session_status_of(m->sessions[i]).client.world_resends == 0);
    }
    dg_close(m);
    free(m);
}

// A session's recorder (purr_session_record), whose records are run again as they come
typedef struct dg_recording {
    dg_world world;   // What the records so far make of the world the recording began from
    uint32_t begins;  // Times it was told to begin
    uint32_t ticks;   // Records run again...
    uint32_t differed; // ...whose world wasn't the one the session gave with it
    uint32_t unread;  // Records that aren't one, aren't the tick after the last, or didn't run
    uint32_t next;    // The tick the next record is of
    uint32_t longest; // The longest record: a tick that ran a big command has the command's bytes
    uint64_t records[1024]; // Each record's hash, by its tick
    uint32_t recorded[1024];
} dg_recording;

static void dg_record_begin(void *user, const void *world, uint32_t tick)
{
    dg_recording *r = user;
    memcpy(&r->world, world, sizeof r->world);
    r->begins++;
    r->next = tick;
}

static void dg_record_tick(void *user, uint32_t tick, const uint8_t *record, uint32_t size, const void *world)
{
    dg_recording *r = user;
    uint32_t said = 0;
    (void)tick;
    if (!r->begins || !purr_replay_tick(record, size, &said) || (r->ticks && said != r->next)
        || !purr_replay(&dg_game, &r->world, record, size, NULL)) {
        r->unread++;
        return;
    }
    r->next = said + 1u;
    r->ticks++;
    if (size > r->longest) r->longest = size;
    if (dg_hash(&r->world) != dg_hash(world)) r->differed++;
    r->records[said % 1024u] = purr_hash(record, size);
    r->recorded[said % 1024u] = said;
}

// A match on small networks, recorded on its host's machine (from its server's journal) and on a player's (from
// the frames it was sent in pieces and the big commands it was sent in parts): every record run again gives the
// world the session gave with it, and a tick's record is the same bytes on both machines. What goes into a record
// goes by a command's size alone (PURR_COMMAND_BYTES), never by the length of the parts that carried it.
PURR_TEST(session_datagram_a_recording_replays_whatever_carried_the_match)
{
    dg_match *m = malloc(sizeof *m);
    dg_recording *host = calloc(1, sizeof *host), *player = calloc(1, sizeof *player);
    PURR_REQUIRE(m && host && player);
    memset(host->recorded, 0xFF, sizeof host->recorded);
    memset(player->recorded, 0xFF, sizeof player->recorded);
    // The recorded player's network carries the least: its parts are 600 bytes where a network that says nothing
    // has 1,000, and a command of 1,000 bytes goes up in chunks where it would go whole
    dg_open(m, 1023u, (const uint32_t[3]){PURR_NET_MTU_LEAST, 0, 1023u}, (purr_net_conditions){0});
    purr_session_record(m->sessions[0], &(purr_session_recorder){.user = host, .begin = dg_record_begin, .tick = dg_record_tick});
    purr_session_record(m->sessions[1], &(purr_session_recorder){.user = player, .begin = dg_record_begin, .tick = dg_record_tick});
    dg_run(m, 1.5);
    for (uint32_t i = 0; i < DG_PLAYERS; i++) {
        PURR_REQUIRE(purr_session_status_of(m->sessions[i]).client.state == PURR_SESSION_CONNECTED);
    }
    for (uint32_t p = 0; p < DG_PLAYERS; p++) PURR_CHECK(dg_commands(m, p, 1.0));
    dg_run(m, 1.0);
    PURR_CHECK(m->differed == 0 && m->wires[1].over == 0 && m->wires[1].received_longest <= PURR_NET_MTU_LEAST);
    PURR_CHECK(m->wires[1].uploaded != 0 && m->wires[1].types[MSG_UPLOAD] > 0); // It sent in parts, and was sent in them
    // (Some 160 ticks: two and a half seconds and the commands' time, at 60 ticks a second)
    PURR_CHECK(host->begins == 1 && host->ticks > 120u && host->differed == 0 && host->unread == 0);
    PURR_CHECK(player->begins == 1 && player->ticks > 100u && player->differed == 0 && player->unread == 0);
    // Four ticks ran a command of 5,000 bytes, which every machine was sent apart from the tick: their records hold it
    PURR_CHECK(host->longest > 5000u && player->longest > 5000u);
    uint32_t same = 0, other = 0, big = 0;
    for (uint32_t i = 0; i < 1024u; i++) {
        if (host->recorded[i] == UINT32_MAX || player->recorded[i] != host->recorded[i]) continue;
        if (host->records[i] == player->records[i]) same++;
        else other++;
    }
    for (uint32_t p = 0; p < DG_PLAYERS; p++) {
        const dg_world *world = purr_session_server_world(m->sessions[0]);
        big += world && world->count[p] == DG_COMMANDS;
    }
    PURR_CHECK(same > 100u && other == 0);
    PURR_CHECK(big == DG_PLAYERS);
    dg_close(m);
    free(player);
    free(host);
    free(m);
}

// A HELLO as a client of this build writes it, saying its network carries `carries`
static uint32_t dg_hello(uint8_t *out, const uint32_t nonce, const uint16_t carries)
{
    purr_writer w = {out, 128u, 0, false, false};
    const uint8_t zero[32] = {0};
    purr_write_u16(&w, 0x5449u);
    purr_write_u8(&w, 39u); // PROTOCOL
    purr_write_u8(&w, MSG_HELLO);
    purr_write_u64(&w, dg_game.hash);
    purr_write_bytes(&w, zero, sizeof zero);
    purr_write_u32(&w, nonce);
    purr_write_u16(&w, 0);
    purr_write_u64(&w, 0);
    purr_write_u8(&w, 0);
    purr_write_bytes(&w, zero, sizeof zero);
    purr_write_u16(&w, carries);
    return w.overflow ? 0u : w.size;
}

// The limit the WELCOME that answers `nonce` says, 0 if none came
static uint32_t dg_welcomed(const purr_transport *t, const uint32_t nonce)
{
    uint8_t data[PURR_NET_MTU];
    purr_address from;
    uint32_t size, said = 0;
    while ((size = t->receive(t->self, &from, data, sizeof data)) > 0) {
        if (size < 10u || data[3] != MSG_WELCOME) continue;
        purr_reader r = {data, size, 4u, false};
        if (purr_read_u32(&r) != nonce) continue;
        purr_reader last = {data, size, size - 2u, false};
        said = purr_read_u16(&last);
    }
    return said;
}

PURR_TEST(session_datagram_a_server_answers_the_lesser_limit_and_none_under_the_least)
{
    purr_loopback *net = purr_loopback_create(5150);
    dg_wire wire;
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &dg_game,
        .transports = {dg_wire_on(&wire, purr_loopback_endpoint(net, 1), 1000u)}}, 0);
    PURR_REQUIRE(server);
    uint8_t hello[128];
    double now = 0;
    // The ones that get no answer first: the game has four players, and a server with no slot left answers nobody
    const struct { uint16_t carries; uint32_t answered; } cases[] = {
        {(uint16_t)(PURR_NET_MTU_LEAST - 1u), 0u},                // Under the least: no match can go on it, and none is offered
        {0u, 0u},
        {1200u, 1000u},                                           // The server's own is the lesser
        {900u, 900u},                                             // The player's is
        {(uint16_t)PURR_NET_MTU_LEAST, PURR_NET_MTU_LEAST},       // The least there is
        {65535u, 1000u},                                          // More than any session sends
    };
    for (uint32_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        const purr_transport peer = purr_loopback_endpoint(net, 10u + i);
        const uint32_t size = dg_hello(hello, 1000u + i, cases[i].carries);
        PURR_REQUIRE(size);
        peer.send(peer.self, purr_loopback_address(1), hello, size);
        for (int k = 0; k < 3; k++) {
            now += 0.01;
            purr_loopback_set_time(net, now);
            purr_server_update(server, now);
        }
        PURR_CHECK(dg_welcomed(&peer, 1000u + i) == cases[i].answered);
    }
    PURR_CHECK(wire.over == 0);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

// A WELCOME for `nonce` as a server of this build writes it for a player with nothing being sent, saying `limit`
static uint32_t dg_welcome(uint8_t *out, const uint32_t nonce, const uint16_t limit)
{
    purr_writer w = {out, 128u, 0, false, false};
    purr_write_u16(&w, 0x5449u);
    purr_write_u8(&w, 39u); // PROTOCOL
    purr_write_u8(&w, MSG_WELCOME);
    purr_write_u32(&w, nonce);
    purr_write_varint(&w, 1);  // The player
    purr_write_u8(&w, 0);
    purr_write_u32(&w, 60);    // The tick rate
    purr_write_u32(&w, 5);     // The server's tick
    purr_write_u32(&w, 0);     // Nothing being sent: its tick, number, kind, size and chunks
    purr_write_u32(&w, 0);
    purr_write_u8(&w, 0);
    purr_write_u32(&w, 0);
    purr_write_u32(&w, 0);
    purr_write_u16(&w, 0);
    purr_write_u16(&w, 0);
    purr_write_u16(&w, 0);
    purr_write_u64(&w, 0xC00C1Eull);
    purr_write_u16(&w, limit);
    return w.overflow ? 0u : w.size;
}

PURR_TEST(session_datagram_a_client_takes_no_limit_past_its_own_network_or_under_the_least)
{
    purr_loopback *net = purr_loopback_create(8086);
    const purr_transport server = purr_loopback_endpoint(net, 1);
    dg_wire wire;
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &dg_game,
        .transport = dg_wire_on(&wire, purr_loopback_endpoint(net, 2), 900u), .server = purr_loopback_address(1), .lead = 2}, 0);
    PURR_REQUIRE(client);
    double now = 0.01;
    purr_loopback_set_time(net, now);
    purr_client_update(client, now);
    // Its HELLO says what its network carries, and names the attempt
    uint8_t data[PURR_NET_MTU];
    purr_address from;
    const uint32_t size = server.receive(server.self, &from, data, sizeof data);
    PURR_REQUIRE(size == 93u && data[3] == MSG_HELLO);
    purr_reader r = {data, size, 44u, false};
    const uint32_t nonce = purr_read_u32(&r);
    purr_reader last = {data, size, size - 2u, false};
    PURR_CHECK(purr_read_u16(&last) == 900u);
    uint8_t welcome[128];
    const uint16_t refused[] = {901u, 1200u, (uint16_t)(PURR_NET_MTU_LEAST - 1u), 0u};
    for (uint32_t i = 0; i < sizeof refused / sizeof refused[0]; i++) {
        const uint32_t n = dg_welcome(welcome, nonce, refused[i]);
        server.send(server.self, from, welcome, n);
        now += 0.01;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        PURR_CHECK(purr_client_status_of(client).player.id == 0); // Not welcomed: the attempt stands
    }
    // Nor a tick rate no match has, which what the client keeps would be sized by
    const uint32_t rates[] = {0u, PURR_TICK_RATE_MOST + 1u, 1u << 20, UINT32_MAX};
    for (uint32_t i = 0; i < sizeof rates / sizeof rates[0]; i++) {
        const uint32_t n = dg_welcome(welcome, nonce, 850u);
        for (int k = 0; k < 4; k++) welcome[10 + k] = (uint8_t)(rates[i] >> (8 * k));
        server.send(server.self, from, welcome, n);
        now += 0.01;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        PURR_CHECK(purr_client_status_of(client).player.id == 0);
    }
    const uint32_t n = dg_welcome(welcome, nonce, 850u);
    server.send(server.self, from, welcome, n);
    now += 0.01;
    purr_loopback_set_time(net, now);
    purr_client_update(client, now);
    PURR_CHECK(purr_client_status_of(client).player.id == 2u);
    // ...and once it's said, another is not this connection's
    const uint32_t other = dg_welcome(welcome, nonce, 900u);
    welcome[8] = 3; // Another player, were it taken
    server.send(server.self, from, welcome, other);
    now += 0.01;
    purr_loopback_set_time(net, now);
    purr_client_update(client, now);
    PURR_CHECK(purr_client_status_of(client).player.id == 2u);
    PURR_CHECK(wire.over == 0);
    purr_client_destroy(client);
    purr_loopback_destroy(net);
}

// A player who comes back from a network of another size (its cookie, another machine), while the server is taking
// an upload of its first machine's in chunks of the old length: the connection's parts are the new length from
// there, the half-taken upload is let go rather than indexed by the new one, and the match goes on.
PURR_TEST(session_datagram_a_player_back_on_a_smaller_network_starts_its_parts_over)
{
    purr_loopback *net = purr_loopback_create(31337);
    dg_wire server_wire, first_wire, second_wire;
    uint32_t user = 1;
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &dg_game,
        .transports = {dg_wire_on(&server_wire, purr_loopback_endpoint(net, 1), 0)}}, 0);
    purr_client *first = purr_client_create(&(purr_client_desc){.game = &dg_game,
        .transport = dg_wire_on(&first_wire, purr_loopback_endpoint(net, 2), 0), .server = purr_loopback_address(1),
        .lead = 2, .sample = dg_sample, .user = &user}, 0);
    PURR_REQUIRE(server && first);
    double now = 0;
    for (int i = 0; i < 180; i++) {
        now += 1.0 / 120.0;
        purr_loopback_set_time(net, now);
        purr_client_update(first, now);
        purr_server_update(server, now);
    }
    const purr_client_status was = purr_client_status_of(first);
    PURR_REQUIRE(was.state == PURR_SESSION_CONNECTED && was.cookie);
    // 20 chunks of 1,000 bytes, 16 of them an update: after one, the server holds an upload that isn't whole
    uint8_t *big = malloc(DG_BACK_BYTES);
    PURR_REQUIRE(big);
    for (uint32_t i = 0; i < DG_BACK_BYTES; i++) big[i] = (uint8_t)(i * 13u);
    big[0] = 0xA5u;
    PURR_REQUIRE(purr_client_send_command(first, big, DG_BACK_BYTES));
    now += 1.0 / 120.0;
    purr_loopback_set_time(net, now);
    purr_client_update(first, now);
    purr_server_update(server, now);
    PURR_CHECK(first_wire.types[MSG_UPLOAD] > 0 && first_wire.types[MSG_UPLOAD] < 20u && first_wire.longest > 1000u);
    // The first machine falls silent, and the player is back from another, whose network carries 800
    purr_client *second = purr_client_create(&(purr_client_desc){.game = &dg_game,
        .transport = dg_wire_on(&second_wire, purr_loopback_endpoint(net, 3), PURR_NET_MTU_LEAST),
        .server = purr_loopback_address(1), .lead = 2, .sample = dg_sample, .user = &user, .cookie = was.cookie}, now);
    PURR_REQUIRE(second);
    uint32_t agreed = 0, differed = 0;
    static uint64_t hashes[1024]; // The server's world after each of its last ticks
    static uint32_t hashed[1024];
    memset(hashed, 0xFF, sizeof hashed);
    bool sent = false;
    for (int i = 0; i < 600; i++) {
        now += 1.0 / 120.0;
        purr_loopback_set_time(net, now);
        purr_client_update(second, now);
        purr_server_update(server, now);
        const purr_client_status status = purr_client_status_of(second);
        if (!sent && status.state == PURR_SESSION_CONNECTED && i > 240) {
            // ...and uploads the same command from there, in chunks of 600
            PURR_CHECK(purr_client_send_command(second, big, DG_BACK_BYTES));
            sent = true;
        }
        const dg_world *world = purr_server_world(server);
        hashes[world->ticks % 1024u] = dg_hash(world);
        hashed[world->ticks % 1024u] = world->ticks;
        const dg_world *verified = purr_client_view(second).verified;
        if (status.state != PURR_SESSION_CONNECTED || !verified || hashed[verified->ticks % 1024u] != verified->ticks) continue;
        if (dg_hash(verified) == hashes[verified->ticks % 1024u]) agreed++;
        else differed++;
    }
    free(big);
    const purr_client_status status = purr_client_status_of(second);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.player.id == was.player.id && status.resyncs == 0 && status.world_resends == 0);
    PURR_CHECK(sent && agreed > 100u && differed == 0);
    // Everything to and from the second machine is its network's size, the world it was sent again included
    PURR_CHECK(second_wire.over == 0 && second_wire.longest <= PURR_NET_MTU_LEAST);
    PURR_CHECK(second_wire.received_longest <= PURR_NET_MTU_LEAST && second_wire.received_longest >= PURR_NET_MTU_LEAST - 179u);
    PURR_CHECK(second_wire.types[MSG_UPLOAD] >= 34u); // 20,000 bytes in chunks of 600
    // The command ran once: the first machine's half was let go, the second's came whole
    const dg_world *world = purr_server_world(server);
    const uint32_t slot = status.player.id - 1u;
    PURR_REQUIRE(slot < DG_PLAYERS);
    PURR_CHECK(world->count[slot] == 1 && world->sequence[slot] == 1);
    PURR_CHECK(server_wire.over == 0);
    purr_client_destroy(second);
    purr_client_destroy(first);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

// A session handed a network that carries less than the least all the same hands it nothing longer than it says:
// the match can't go on it (what it lacks is lost), and that's all that goes wrong.
PURR_TEST(session_datagram_nothing_longer_goes_on_a_network_under_the_least)
{
    dg_match *m = malloc(sizeof *m);
    PURR_REQUIRE(m);
    dg_open(m, 500u, (const uint32_t[3]){0, 0, 0}, (purr_net_conditions){0});
    dg_run(m, 1.0);
    PURR_CHECK(m->wires[0].sent > 0 && m->wires[0].types[MSG_WELCOME] > 0); // It carried what fits it...
    PURR_CHECK(m->wires[0].over == 0 && m->wires[0].longest <= 500u);       // ...and was handed nothing else
    for (uint32_t i = 1; i < DG_PLAYERS; i++) { // Nobody is in a match whose world can't reach them
        PURR_CHECK(purr_session_status_of(m->sessions[i]).client.state != PURR_SESSION_CONNECTED);
    }
    dg_close(m);
    free(m);
}

static dg_wire network_wire;
static uint32_t network_limit;
static purr_loopback *network_net;

static bool network_host(void *self, purr_transport *out)
{
    (void)self;
    *out = dg_wire_on(&network_wire, purr_loopback_endpoint(network_net, 1), network_limit);
    return true;
}

static bool network_join(void *self, const char *address, purr_transport *out, purr_address *server)
{
    (void)self; (void)address;
    *out = dg_wire_on(&network_wire, purr_loopback_endpoint(network_net, 2), network_limit);
    *server = purr_loopback_address(1);
    return true;
}

PURR_TEST(session_datagram_a_games_network_under_the_least_is_refused_and_closed)
{
    network_net = purr_loopback_create(1);
    const purr_network network = {.host = network_host, .join = network_join};
    purr_network_match match;
    purr_transport made = {0};
    purr_address server;
    network_limit = PURR_NET_MTU_LEAST - 1u;
    PURR_CHECK(!purr_network_match_host(&match, &network, &made));
    PURR_CHECK(network_wire.closed && !match.on && !made.send);
    PURR_CHECK(!purr_network_match_join(&match, &network, "anywhere", &made, &server));
    PURR_CHECK(network_wire.closed && !match.on && !made.send);
    network_limit = PURR_NET_MTU_LEAST;
    PURR_CHECK(purr_network_match_host(&match, &network, &made));
    PURR_CHECK(!network_wire.closed && match.on && made.datagram == PURR_NET_MTU_LEAST);
    network_limit = 0;
    PURR_CHECK(purr_network_match_join(&match, &network, "anywhere", &made, &server));
    PURR_CHECK(match.on && made.datagram == 0 && purr_transport_datagram(&made) == PURR_NET_MTU);
    purr_loopback_destroy(network_net);
}

// Keep the host and two observers alive across every reconnect. Bound the telemetry
// independently of duration, so it cannot hide growth in the sessions themselves.
static uint32_t dg_percentile(const uint32_t *bins, uint32_t samples, uint32_t percent)
{
    uint64_t remaining = ((uint64_t)samples * percent + 99u) / 100u;
    for (uint32_t i = 0; i < 10000; i++) {
        if (remaining <= bins[i]) return i;
        remaining -= bins[i];
    }
    return 10000;
}

PURR_TEST(session_datagram_endurance)
{
    const char *setting = getenv("PURR_SOAK_CYCLES");
    char *end = NULL;
    const unsigned long cycles = setting ? strtoul(setting, &end, 10) : 2;
    PURR_REQUIRE(cycles && cycles <= 100000 && (!setting || !*end));
#if __has_feature(address_sanitizer)
    const size_t initial = __sanitizer_get_current_allocated_bytes();
    size_t floor_bytes = SIZE_MAX;
#endif
    dg_match *m = malloc(sizeof *m);
    PURR_REQUIRE(m);
    const purr_net_conditions impaired = {.latency = 0.04, .jitter = 0.03, .loss = 0.05};
    dg_open(m, 0, (const uint32_t[3]){0, 0, 0}, impaired);
    dg_run(m, 4.0);
    uint32_t bins[10001] = {0}, samples = 0;
    uint64_t replayed = 0;
    size_t baseline = 0, live = 0;
    bool ok = true;
    for (uint32_t cycle = 1; cycle <= cycles && ok; cycle++) {
        const uint32_t peer = 3;
        const purr_client_status before = purr_session_status_of(m->sessions[peer]).client;
        const uint32_t previous = m->last_agreed[peer];
        if (before.state != PURR_SESSION_CONNECTED || !previous || before.resyncs) {
            ok = false;
            break;
        }
        replayed += before.again_ticks;
        if (cycle % 2 == 0) m->wires[peer].drops = 1u << MSG_BYE;
        purr_session_leave(m->sessions[peer]);
        dg_run(m, 0.25);
        purr_session_join(m->sessions[peer], dg_wire_on(&m->wires[peer], purr_loopback_endpoint(m->net, peer + 1), 0),
                          purr_loopback_address(1), m->now);
        for (uint32_t frame = 0; frame < 1170; frame++) {
            const uint64_t start = purr_time_now_ns();
            dg_run(m, 1.0 / 120.0);
            const uint64_t us = (purr_time_now_ns() - start) / 1000;
            bins[us < 10000 ? us : 10000]++;
            samples++;
            if (m->differed) break;
        }
        const dg_world *host = purr_session_server_world(m->sessions[0]);
        ok = !m->differed && m->last_agreed[peer] > previous;
        for (uint32_t i = 1; i < DG_PLAYERS; i++) {
            const purr_client_status status = purr_session_status_of(m->sessions[i]).client;
            if (status.state != PURR_SESSION_CONNECTED || status.resyncs || host->ticks - m->last_agreed[i] > 120 ||
                (i == peer && status.player.id != before.player.id)) {
                printf("cycle=%u client=%u state=%d resyncs=%u last_verified=%u\n",
                       cycle, i, (int)status.state, status.resyncs, m->last_agreed[i]);
                ok = false;
            }
        }
#if __has_feature(address_sanitizer)
        live = __sanitizer_get_current_allocated_bytes();
        // Transient in-flight buffers can add over a MiB. Compare the low
        // points of complete windows against the warmed-up match at cycle 20.
        if (live < floor_bytes) floor_bytes = live;
        if (cycle % 20 == 0) {
            if (cycle == 20) baseline = live;
            if (floor_bytes > baseline + 1024 * 1024) {
                printf("sustained growth: window minimum=%zu baseline=%zu\n", floor_bytes, baseline);
                ok = false;
            }
            floor_bytes = SIZE_MAX;
        }
#endif
        if (!ok || cycle == cycles || cycle % 100 == 0 || cycle == 20) {
            uint64_t total = replayed;
            for (uint32_t i = 1; i < DG_PLAYERS; i++) total += purr_session_status_of(m->sessions[i]).client.again_ticks;
            printf("cycles=%u simulated_s=%.2f tick=%u first_difference=%u replayed=%llu update_us_p50=%u p95=%u p99=%u live_bytes=%zu baseline=%zu\n",
                   cycle, m->now, host->ticks, m->first_difference, (unsigned long long)total,
                   dg_percentile(bins, samples, 50), dg_percentile(bins, samples, 95), dg_percentile(bins, samples, 99),
                   live, baseline);
            fflush(stdout);
        }
    }
    dg_close(m);
    free(m);
#if __has_feature(address_sanitizer)
    const size_t after = __sanitizer_get_current_allocated_bytes();
    printf("before_open=%zu after_close=%zu\n", initial, after);
    PURR_CHECK(after <= initial + 65536);
#endif
    PURR_CHECK(ok);
}

// Each seed is a fresh match. Replaying a failure needs no previous scenarios, wall clock or OS randomness.
typedef struct dg_scenarios {
    uint64_t ticks, replayed, resends, late, digest, checks;
    uint64_t host_bytes, peer_bytes, chunk_bytes, spare_bytes, datagrams;
    uint32_t recovery[10001], joins, lost_byes, outages, stalls, migrations, slow_phases, max_view_lag_ms;
} dg_scenarios;

static uint32_t dg_pick(uint32_t *state, const uint32_t count)
{
    uint32_t x = (*state += 0x9E3779B9u);
    x = (x ^ (x >> 16)) * 0x7FEB352Du;
    x = (x ^ (x >> 15)) * 0x846CA68Bu;
    return (x ^ (x >> 16)) % count;
}

// A 30 Hz host rendering a 60 Hz simulation advances two ticks per update. Keep the intermediate
// hashes too, or clients that happen to confirm only odd ticks can look permanently behind.
static void dg_remember(void *user, const void *world, uint32_t tick)
{
    (void)tick;
    dg_match *m = user;
    const uint32_t n = ((const dg_world *)world)->ticks;
    m->hashed[n % 1024u] = n;
    m->hashes[n % 1024u] = dg_hash(world);
}

static void dg_remember_tick(void *user, uint32_t tick, const uint8_t *record, uint32_t size, const void *world)
{
    (void)record; (void)size;
    dg_remember(user, world, tick);
}

// Require all peers to confirm a new host tick after each transition. Commands must arrive once with
// their original bytes and per-player order on every machine. A stale pre-reconnect view cannot pass.
static bool dg_converged(dg_match *m, uint32_t rate, const uint32_t ids[DG_PLAYERS],
                         const uint32_t counts[DG_PLAYERS], const uint64_t hashes[DG_PLAYERS],
                         dg_scenarios *totals, purr_net_conditions net, uint32_t seed, const char *phase)
{
    const dg_world *host = purr_session_server_world(m->sessions[0]);
    if (!host) return false;
    const uint32_t target = host->ticks + 2;
    const double deadline = m->now + 12;
    bool restored = false;
    while (m->now < deadline && !m->differed) {
        // Distinguish slow progress on a persistently degraded network from a stuck connection.
        // After ten simulated seconds give the peers two on a clean link to catch up.
        if (!restored && m->now >= deadline - 2) {
            purr_loopback_set_conditions(m->net, (purr_net_conditions){0});
            printf("slow phase=%s PURR_SCENARIO_SEED=%u PURR_SCENARIOS=1 host_tick=%u\n", phase, seed, host->ticks);
            totals->slow_phases++;
            restored = true;
        }
        dg_run(m, m->step);
        host = purr_session_server_world(m->sessions[0]);
        if (!host) return false;
        bool ready = host->ticks >= target;
        for (uint32_t i = 0; i < DG_PLAYERS; ++i) {
            const purr_client_status s = purr_session_status_of(m->sessions[i]).client;
            if (s.resyncs || m->wires[i].over || s.state == PURR_SESSION_OFFLINE) return false;
            if (s.state != PURR_SESSION_CONNECTED) {
                ready = false;
                continue;
            }
            if (ids[i] && ids[i] != s.player.id) return false;
            if (i && (m->last_agreed[i] < target || m->last_agreed[i] + rate < host->ticks
                      || s.verified_tick + rate < host->ticks)) ready = false;
            const dg_world *view = i ? purr_session_view(m->sessions[i]).verified : host;
            if (view && s.verified_tick > view->ticks) {
                const uint32_t lag = (s.verified_tick - view->ticks) * 1000 / rate;
                if (lag > totals->max_view_lag_ms) totals->max_view_lag_ms = lag;
            }
            if (!view || memcmp(view->count, counts, sizeof view->count)
                || memcmp(view->commands, hashes, sizeof view->commands)) ready = false;
        }
        if (ready) {
            if (restored) purr_loopback_set_conditions(m->net, net);
            return !m->differed;
        }
    }
    return false;
}

static void dg_status_add(dg_scenarios *totals, purr_client_status status)
{
    totals->replayed += status.again_ticks;
    totals->resends += status.world_resends;
    totals->late += status.late_ticks;
}

// A rejoin or takeover replaces its endpoint. Account for each endpoint exactly once.
static void dg_traffic(dg_scenarios *totals, const dg_wire *w, bool host)
{
    if (host) totals->host_bytes += w->bytes;
    else totals->peer_bytes += w->bytes;
    totals->chunk_bytes += w->chunks;
    totals->spare_bytes += w->spares;
    totals->datagrams += w->sent;
}

static bool dg_scenario(uint32_t seed, dg_match *m, dg_scenarios *totals)
{
    uint32_t r = seed;
    const uint32_t rate = dg_pick(&r, 2) ? 60 : 30;
    const uint32_t fps = 30u << dg_pick(&r, 3);
    const uint32_t latency = dg_pick(&r, 81), jitter = dg_pick(&r, 51), loss = dg_pick(&r, 11);
    const purr_net_conditions net = {.latency = latency * .001, .jitter = jitter * .001, .loss = loss * .01};
    uint32_t mtu[DG_PLAYERS + 1];
    for (uint32_t i = 0; i <= DG_PLAYERS; i++)
        mtu[i] = PURR_NET_MTU_LEAST + dg_pick(&r, PURR_NET_MTU - PURR_NET_MTU_LEAST + 1);
    const uint32_t peer = 1 + dg_pick(&r, DG_PLAYERS - 1);
    const bool lost_bye = dg_pick(&r, 2) != 0;
    const uint32_t gap = 100 + dg_pick(&r, 401);
    const uint32_t blackout = dg_pick(&r, 2) ? 100 + dg_pick(&r, 501) : 0;
    const uint32_t stall = dg_pick(&r, 2) ? 40 + dg_pick(&r, 161) : 0;
    uint32_t ids[DG_PLAYERS] = {0}, counts[DG_PLAYERS] = {0};
    uint64_t hashes[DG_PLAYERS] = {0};
    const char *phase = "join";
    dg_open_seeded(m, mtu[0], mtu + 1, net, seed, rate, fps);
    purr_session_record(m->sessions[0], &(purr_session_recorder){.user = m, .begin = dg_remember, .tick = dg_remember_tick});
    if (!dg_converged(m, rate, ids, counts, hashes, totals, net, seed, phase)) goto failed;
    uint32_t occupied = 0;
    for (uint32_t i = 0; i < DG_PLAYERS; i++) {
        const purr_client_status s = purr_session_status_of(m->sessions[i]).client;
        ids[i] = s.player.id;
        if (!ids[i] || ids[i] > DG_PLAYERS || (occupied & (1u << ids[i]))) goto failed;
        occupied |= 1u << ids[i];
    }
    for (uint32_t round = 1; round <= 2; round++) {
        if (round == 2) {
            phase = "rejoin";
            dg_status_add(totals, purr_session_status_of(m->sessions[peer]).client);
            if (lost_bye) m->wires[peer].drops = 1u << MSG_BYE;
            purr_session_leave(m->sessions[peer]);
            dg_run(m, gap * .001);
            const double began = m->now;
            dg_traffic(totals, &m->wires[peer], false);
            purr_session_join(m->sessions[peer], dg_wire_on(&m->wires[peer], purr_loopback_endpoint(m->net, peer + 1),
                              mtu[DG_PLAYERS]), purr_loopback_address(1), m->now);
            if (!dg_converged(m, rate, ids, counts, hashes, totals, net, seed, phase)) goto failed;
            const uint32_t ms = (uint32_t)((m->now - began) * 1000);
            totals->recovery[ms < 10000 ? ms : 10000]++;
            totals->joins++;
            totals->lost_byes += lost_bye;
        }
        phase = round == 1 ? "commands before rejoin" : "commands after rejoin";
        if (round == 2 && blackout) purr_loopback_set_conditions(m->net, (purr_net_conditions){.loss = 1});
        for (uint32_t i = 0; i < DG_PLAYERS; ++i) {
            const uint32_t size = dg_sizes[dg_pick(&r, DG_COMMANDS)];
            const uint64_t hash = dg_send_big(m, i, round, size);
            if (!hash) goto failed;
            const uint32_t slot = ids[i] - 1;
            counts[slot]++;
            hashes[slot] = hashes[slot] * 1099511628211ull ^ hash;
        }
        if (round == 2 && blackout) {
            dg_run(m, blackout * .001);
            purr_loopback_set_conditions(m->net, net);
            totals->outages++;
        }
        if (round == 1 && stall) {
            m->host_paused_until = m->now + stall * .001;
            totals->stalls++;
        }
        if (!dg_converged(m, rate, ids, counts, hashes, totals, net, seed, phase)) goto failed;
    }
    if (seed % 16 == 1) {
        // The returning peer becomes host. Isolate the room handover from network loss so every
        // survivor hears the departure and starts with up-to-date player reservations.
        phase = "handover";
        purr_loopback_set_conditions(m->net, (purr_net_conditions){0});
        purr_session_set_room(m->sessions[0], "ABCDEF", "key");
        dg_run(m, 2);
        purr_session_leave(m->sessions[0]);
        dg_run(m, .2);
        for (uint32_t i = 1; i < DG_PLAYERS; ++i) {
            char code[PURR_ROOM_CODE_LENGTH + 1], key[PURR_ROOM_KEY_LENGTH + 1];
            if (!purr_session_migrating(m->sessions[i], code, key) || strcmp(code, "ABCDEF") || strcmp(key, "key"))
                goto failed;
        }
        for (uint32_t i = 1; i < DG_PLAYERS; ++i) dg_traffic(totals, &m->wires[i], false);
        m->host_index = peer;
        memset(m->last_agreed, 0, sizeof m->last_agreed);
        purr_session_take_over(m->sessions[peer], dg_wire_on(&m->wires[peer], purr_loopback_endpoint(m->net, 5),
                               mtu[DG_PLAYERS]), m->now);
        purr_session_record(m->sessions[peer], &(purr_session_recorder){
            .user = m, .begin = dg_remember, .tick = dg_remember_tick});
        for (uint32_t i = 1; i < DG_PLAYERS; ++i) {
            if (i != peer) purr_session_join(m->sessions[i], dg_wire_on(&m->wires[i],
                purr_loopback_endpoint(m->net, 5 + i), mtu[i]), purr_loopback_address(5), m->now);
        }
        phase = "after migration";
        dg_run(m, 2);
        const dg_world *next = purr_session_server_world(m->sessions[peer]);
        if (!next || m->differed || memcmp(next->count, counts, sizeof counts)
            || memcmp(next->commands, hashes, sizeof hashes)) goto failed;
        for (uint32_t i = 1; i < DG_PLAYERS; ++i) {
            const purr_client_status s = purr_session_status_of(m->sessions[i]).client;
            if (s.state != PURR_SESSION_CONNECTED || s.player.id != ids[i] || s.resyncs || m->wires[i].over
                || (i != peer && m->last_agreed[i] + rate < next->ticks)) goto failed;
        }
        totals->migrations++;
    }
    const dg_world *world = purr_session_server_world(m->sessions[m->host_index]);
    for (uint32_t i = 0; i < DG_PLAYERS; ++i) dg_traffic(totals, &m->wires[i], !i || i == m->host_index);
    totals->ticks += world->ticks;
    totals->checks += m->unique_checks;
    totals->digest = totals->digest * 1099511628211ull ^ dg_hash(world);
    for (uint32_t i = 1; i < DG_PLAYERS; ++i) {
        dg_status_add(totals, purr_session_status_of(m->sessions[i]).client);
    }
    return true;
failed:
    printf("replay PURR_SCENARIO_SEED=%u PURR_SCENARIOS=1 phase=%s now=%.3f rate=%u fps=%u latency_ms=%u "
           "jitter_ms=%u loss_pct=%u mtu=%u,%u,%u,%u returning=%u next_mtu=%u lost_bye=%u gap_ms=%u "
           "blackout_ms=%u stall_ms=%u first_difference=%u\n",
           seed, phase, m->now, rate, fps, latency, jitter, loss, mtu[0], mtu[1], mtu[2], mtu[3], peer,
           mtu[DG_PLAYERS], (unsigned)lost_bye, gap, blackout, stall, m->first_difference);
    for (uint32_t i = 0; i < DG_PLAYERS; ++i) {
        const purr_client_status s = purr_session_status_of(m->sessions[i]).client;
        printf("peer=%u state=%d reason=%d id=%u expected=%u verified=%u last_agreed=%u resyncs=%u oversize=%u\n",
               i, (int)s.state, (int)s.reason, (unsigned)s.player.id, ids[i], s.verified_tick, m->last_agreed[i],
               s.resyncs, m->wires[i].over);
        const dg_world *view = i ? purr_session_view(m->sessions[i]).verified : purr_session_server_world(m->sessions[0]);
        if (view) {
            printf("  shown=%u commands=%u,%u,%u,%u match=%u\n", view->ticks, view->count[0], view->count[1],
                   view->count[2], view->count[3], (unsigned)!memcmp(view->commands, hashes, sizeof view->commands));
        }
    }
    return false;
}

static uint32_t dg_setting(const char *name, const uint32_t fallback)
{
    const char *value = getenv(name);
    if (!value) return fallback;
    if (*value < '0' || *value > '9') return 0;
    char *end;
    const unsigned long long n = strtoull(value, &end, 10);
    return *end || n > UINT32_MAX ? 0 : (uint32_t)n;
}

PURR_TEST(session_datagram_random_scenarios)
{
    const uint32_t first = dg_setting("PURR_SCENARIO_SEED", 1), count = dg_setting("PURR_SCENARIOS", 3);
    PURR_REQUIRE(first && count && count <= 100000 && first <= UINT32_MAX - (count - 1));
    dg_scenarios totals = {0};
    dg_match *m = malloc(sizeof *m);
    PURR_REQUIRE(m);
    for (uint32_t i = 0; i < count; ++i) {
        const bool ok = dg_scenario(first + i, m, &totals);
        dg_close(m);
        if (!ok) {
            free(m);
            PURR_REQUIRE(ok);
        }
        if ((i + 1) % 256 == 0 || i + 1 == count) {
            printf("seeds=%u..%u ticks=%llu hash_checks=%llu commands=%u rejoins=%u lost_byes=%u outages=%u "
                   "stalls=%u migrations=%u slow_phases=%u max_view_lag_ms=%u recovery_ms_p50=%u p95=%u p99=%u "
                   "replayed=%llu late=%llu resends=%llu digest=%016llx\n",
                   first, first + i, (unsigned long long)totals.ticks, (unsigned long long)totals.checks,
                   (i + 1) * DG_PLAYERS * 2, totals.joins, totals.lost_byes, totals.outages, totals.stalls,
                   totals.migrations, totals.slow_phases, totals.max_view_lag_ms,
                   dg_percentile(totals.recovery, totals.joins, 50), dg_percentile(totals.recovery, totals.joins, 95),
                   dg_percentile(totals.recovery, totals.joins, 99), (unsigned long long)totals.replayed,
                   (unsigned long long)totals.late, (unsigned long long)totals.resends, (unsigned long long)totals.digest);
            printf("offered datagrams=%llu host_bytes=%llu peer_bytes=%llu chunk_bytes=%llu spare_bytes=%llu\n",
                   (unsigned long long)totals.datagrams, (unsigned long long)totals.host_bytes,
                   (unsigned long long)totals.peer_bytes, (unsigned long long)totals.chunk_bytes,
                   (unsigned long long)totals.spare_bytes);
            PURR_CHECK(totals.host_bytes >= totals.chunk_bytes + totals.spare_bytes &&
                       totals.chunk_bytes >= (uint64_t)(i + 1) * (DG_PLAYERS - 1) * sizeof(dg_world) &&
                       totals.peer_bytes && totals.host_bytes + totals.peer_bytes <= totals.datagrams * PURR_NET_MTU);
            fflush(stdout);
        }
    }
    free(m);
}
