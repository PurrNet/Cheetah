// What a game's Sanitize costs a match: a server's and a player's update with a server, and a player's in a room with none,
// by what the players do. A line a case: the times of an update in microseconds (the median, and the mean, which has the
// ticks run again in it), the ticks a player ran again for each tick, and the bytes sent. `world` is the match's last hash,
// the same before and after a change that only makes this faster.
//
//     purr_perf_sanitize [served | room | asked] [still | walks | looks | clicks | steps] [players] [bodies]

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/session.h"
#include "purr/sha256.h"
#include "purr/time.h"

enum { MOST = 64, WARMUP = 180, FRAMES = 600, ALL = WARMUP + FRAMES, DELAY = 2, SEED = 87, MESSAGES = 4 * ALL };

#define MUST(condition) \
    do { \
        if (!(condition)) { \
            printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            exit(1); \
        } \
    } while (0)

typedef enum does { STILL, WALKS, LOOKS, CLICKS, STEPS, DOES } does;
static const char *const names[DOES] = {"still", "walks", "looks", "clicks", "steps"};
static does plays;

static void play(const uint32_t slot, const uint32_t tick, Controls *in)
{
    static const float ways[4][2] = {{0.6f, 0.8f}, {-1.0f, 0.5f}, {0.0f, -1.0f}, {0.3f, 0.1f}};
    const uint32_t way = plays == STILL ? 0u : (tick / 10u + slot) & 3u;
    *in = (Controls){.move = purr_f2(ways[way][0], ways[way][1]), .weapon = 2, .fire = true};
#ifdef MOVES
    if (plays == LOOKS) in->look = purr_f2((float)((tick * 7u + slot) % 11u) - 5.5f, 0.25f);
    if (plays == CLICKS) in->steps = (tick + slot) % 10u == 0;
    in->autoStep = plays == STEPS;
#endif
}

static int compare(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static void say(const char *what, uint64_t times[FRAMES])
{
    uint64_t all = 0;
    qsort(times, FRAMES, sizeof *times, compare);
    // (The slowest one in a hundred is the machine's: another program's turn)
    for (int i = 0; i < FRAMES - FRAMES / 100; i++) all += times[i];
    printf("  %s %8.1f / %8.1f us", what, (double)times[FRAMES / 2] * 1e-3, (double)all * 1e-3 / (FRAMES - FRAMES / 100));
}

static void fill(void *world, const uint32_t bodies) { ((purr_world *)world)->Bodies.wanted = (int32_t)bodies; }

// ---- With a server ----

static uint64_t sent_bytes;
static purr_transport under;

static void counted_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    sent_bytes += size;
    under.send(self, to, data, size);
}

static void sample(void *user, const uint32_t tick, void *input)
{
    Controls in;
    play((uint32_t)(uintptr_t)user, tick, &in);
    *(Controls *)input = in;
}

static void served(const uint32_t players, const uint32_t bodies)
{
    static uint64_t times[2][FRAMES];
    static purr_client *clients[MOST];
    purr_loopback *net = purr_loopback_create(7);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03});
    under = purr_loopback_endpoint(net, 1);
    purr_transport counted = under;
    counted.send = counted_send;
    double now = 0.0;
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60, .transports = {counted}}, now);
    MUST(server);
    fill((void *)(uintptr_t)purr_server_world(server), bodies);
    for (uint32_t i = 0; i < players; i++) {
        clients[i] = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2u + i),
            .server = purr_loopback_address(1), .sample = sample, .user = (void *)(uintptr_t)i, .lead = 1, .lead_frame = true}, now);
        MUST(clients[i]);
    }
    uint32_t again = 0, ran = 0;
    for (int f = -WARMUP; f < FRAMES; f++) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        if (!f) {
            sent_bytes = 0;
            const purr_client_status then = purr_client_status_of(clients[0]);
            again = then.again_ticks;
            ran = then.verified_tick;
        }
        const uint64_t t0 = purr_time_now_ns();
        purr_client_update(clients[0], now);
        const uint64_t t1 = purr_time_now_ns();
        for (uint32_t i = 1; i < players; i++) purr_client_update(clients[i], now);
        const uint64_t t2 = purr_time_now_ns();
        purr_server_update(server, now);
        const uint64_t t3 = purr_time_now_ns();
        if (f < 0) continue;
        times[0][f] = t3 - t2;
        times[1][f] = t1 - t0;
    }
    uint32_t resyncs = 0, repairs = 0, late = 0;
    for (uint32_t i = 0; i < players; i++) {
        const purr_client_status s = purr_client_status_of(clients[i]);
        MUST(s.state == PURR_SESSION_CONNECTED);
        resyncs += s.resyncs + s.world_resends;
        repairs += s.repairs;
        late += s.late_ticks;
    }
    const purr_client_status s = purr_client_status_of(clients[0]);
    printf("served %-6s %2u players, %5u bodies:", names[plays], players, bodies);
    say("server", times[0]);
    say("player", times[1]);
    printf("  again %.2f a tick  sent %.1f kB/s a player  %u resyncs, %u repairs, %u late  world %016" PRIx64 "\n",
        (double)(s.again_ticks - again) / (s.verified_tick - ran), (double)sent_bytes / 1e3 / (FRAMES / 60.0) / players, resyncs, repairs, late,
        purr_world_hash(purr_server_world(server)));
    for (uint32_t i = 0; i < players; i++) purr_client_destroy(clients[i]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

// ---- In a room: one player's machine, the others' inputs written as theirs would, and the relay between them ----

#ifndef HIDDEN
typedef struct message {
    uint32_t due, size;
    uint8_t bytes[PURR_NET_MTU];
} message;

static struct {
    message *in;
    uint32_t from, count, frame, tick;
    uint8_t inputs[ALL + 64][256], sizes[ALL + 64];
    uint32_t arrives[ALL + 64];
    uint64_t hashes[ALL + 64];
    bool said[ALL + 64];
    uint8_t previous[MOST][256];
    uint32_t previous_size[MOST];
    uint32_t bodies, sent;
} room;

static void tell_part(const uint8_t *type, const void *bytes, const uint32_t size)
{
    MUST(room.count < MESSAGES);
    message *m = &room.in[room.count++];
    const uint32_t before = type ? 1u : 0u;
    MUST(size + before <= sizeof m->bytes);
    m->due = room.frame + DELAY;
    m->size = size + before;
    if (type) m->bytes[0] = *type;
    memcpy(m->bytes + before, bytes, size);
}

// A message, in parts where it's longer than a datagram
static void tell(const uint8_t *bytes, uint32_t size)
{
    enum { PART = PURR_NET_MTU - 1 };
    if (size <= PURR_NET_MTU) {
        tell_part(NULL, bytes, size);
        return;
    }
    for (; size > PART; bytes += PART, size -= PART) tell_part(&(const uint8_t){0x8c}, bytes, PART);
    tell_part(&(const uint8_t){0x8d}, bytes, size);
}

static void room_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    (void)self, (void)to;
    const uint8_t *m = data;
    purr_reader r = {m, size, 1, false};
    const uint32_t number = size >= 5u ? purr_read_u32(&r) : 0;
    if (m[0] == 0x10) {
        MUST(number < ALL + 64 && size > 5u && size - 5u <= sizeof room.inputs[0]);
        memcpy(room.inputs[number], m + 5, size - 5u);
        room.sizes[number] = (uint8_t)(size - 5u);
        room.arrives[number] = room.frame + DELAY;
        room.sent += size;
    } else if (m[0] == 0x13) {
        MUST(number < ALL + 64);
        room.hashes[number] = purr_read_u64(&r);
        room.said[number] = true;
    }
}

static uint32_t room_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    (void)self;
    if (room.from == room.count || room.in[room.from].due > room.frame) return 0;
    const message *m = &room.in[room.from++];
    MUST(m->size <= capacity);
    memcpy(data, m->bytes, m->size);
    *from = purr_loopback_address(1);
    return m->size;
}

static void room_close(void *self) { (void)self; }

static void mask(purr_writer *w, const uint64_t set, const uint32_t players)
{
    for (uint32_t at = 0; at < players; at += 8u) purr_write_u8(w, (uint8_t)(set >> at));
}

// A tick as the relay closes it, and the match as it says it
static void close_tick(const uint32_t players, purr_world *truth, uint64_t *hash)
{
    static uint8_t bytes[4096];
    static Controls held[MOST]; // The measured player's by tick, as theirs may come as what differs from an earlier one
    static Controls own[ALL + 64];
    const uint32_t tick = room.tick;
    if (!tick) memset(held, 0, sizeof held);
    uint64_t late = 0, same = 0;
    purr_writer w = {bytes, sizeof bytes, 0, false, false};
    purr_write_u8(&w, 0x82);
    purr_write_varint(&w, tick);
    const uint32_t flags_at = w.size;
    purr_write_u8(&w, 0);
    if (!tick) {
        purr_write_varint(&w, players);
        for (uint32_t i = 0; i < players; i++) {
            purr_write_bytes(&w, (const uint8_t[]){0, (uint8_t)i}, 2);
            purr_game_api.player_joined(truth, purr_player_from_index((int32_t)i));
        }
        memset(room.previous_size, 0, sizeof room.previous_size);
    }
    static uint8_t now[MOST][256];
    uint32_t sizes[MOST];
    for (uint32_t i = 0; i < players; i++) {
        const uint64_t bit = UINT64_C(1) << i;
        if (tick % 300u == 0) room.previous_size[i] = 0;
        Controls in;
        if (i) {
            play(i, tick, &in);
            now[i][0] = 0;
            sizes[i] = 1u + purr_game_api.write_input(&in, now[i] + 1, 254);
            MUST(purr_game_api.read_input(now[i] + 1, sizes[i] - 1u, &in));
            uint8_t less[256] = {1}; // As what differs from the tick's before, where that's shorter
            const uint32_t n = tick % 300u ? 1u + purr_game_api.write_input_delta(&in, &held[i], less + 1, 254) : 256u;
            if (n > 1u && n < sizes[i]) memcpy(now[i], less, sizes[i] = n);
        } else {
            sizes[0] = room.arrives[tick] <= room.frame ? room.sizes[tick] : 0;
            memcpy(now[0], room.inputs[tick], sizes[0]);
            in = held[0];
            if (sizes[0] && now[0][0]) MUST(purr_game_api.read_input_delta(now[0] + 1, sizes[0] - 1u, &own[tick - now[0][0]], &in));
            else if (sizes[0]) MUST(purr_game_api.read_input(now[0] + 1, sizes[0] - 1u, &in));
            else if (purr_game_api.spend_input) purr_game_api.spend_input(&in);
            own[tick] = in;
        }
        held[i] = in;
        if (sizes[i]) purr_world_set_input(truth, purr_player_from_index((int32_t)i), in);
        if (!sizes[i]) late |= bit;
        else if (sizes[i] == room.previous_size[i] && !memcmp(now[i], room.previous[i], sizes[i])) same |= bit;
        room.previous_size[i] = sizes[i];
        memcpy(room.previous[i], now[i], sizes[i]);
    }
    if (late) mask(&w, late, players);
    if (same) mask(&w, same, players);
    for (uint32_t i = 0; i < players; i++) {
        if ((late | same) >> i & 1u) continue;
        purr_write_u8(&w, (uint8_t)sizes[i]);
        purr_write_bytes(&w, now[i], sizes[i]);
    }
    MUST(!w.overflow);
    bytes[flags_at] = (uint8_t)((tick ? 0u : 1u) | (late ? 2u : 0u) | (same ? 4u : 0u));
    tell(bytes, w.size);
    purr_world_tick(truth);
    *hash = purr_world_hash(truth);
    room.tick++;
}

static uint32_t opened_bodies;
static void start_filled(void *world, const float dt, const void *opening, const uint32_t seed)
{
    purr_game_api.start(world, dt, opening, seed);
    fill(world, opened_bodies);
}

static void in_room(const uint32_t players, const uint32_t bodies)
{
    static uint64_t times[FRAMES], hashes[ALL + 64];
    static purr_world truth;
    message *in = room.in ? room.in : malloc(sizeof *in * MESSAGES);
    MUST(in);
    memset(&room, 0, sizeof room);
    room.in = in;
    purr_game game = purr_game_api;
    opened_bodies = bodies;
    game.start = start_filled;
    start_filled(&truth, 1.0f / 60.0f, NULL, SEED);
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &game, .sample = sample});
    purr_session_join_consensus(s, (purr_transport){.send = room_send, .receive = room_receive, .close = room_close},
        purr_loopback_address(1), NULL, 0);
    uint8_t bytes[80];
    purr_writer w = {bytes, sizeof bytes, 0, false, false};
    purr_write_bytes(&w, (const uint8_t[]){0x80, 3, (uint8_t)players, 0}, 4);
    purr_write_u32(&w, SEED);
    purr_write_u32(&w, 216000);
    purr_write_u32(&w, 60);
    purr_write_u32(&w, 0);
    purr_write_bytes(&w, (const uint8_t[32]){0}, 32);
    purr_write_u32(&w, 0);
    purr_write_u8(&w, 254);
    purr_write_u8(&w, 1);
    tell(bytes, w.size);
    uint32_t again = 0, ran = 0;
    for (int f = -WARMUP; f < FRAMES; f++) {
        room.frame++;
        if (room.frame > 12u) close_tick(players, &truth, &hashes[room.tick]);
        if (!f) {
            const purr_client_status then = purr_session_status_of(s).client;
            again = then.again_ticks;
            ran = then.verified_tick;
            room.sent = 0;
        }
        const uint64_t t0 = purr_time_now_ns();
        purr_session_update(s, room.frame / 60.0);
        const uint64_t t1 = purr_time_now_ns();
        purr_session_event event;
        while (purr_session_next_event(s, &event))
            if (event.kind == PURR_SESSION_DISCONNECTED_EVENT) printf("out of the room: %s\n", event.message);
        if (f >= 0) times[f] = t1 - t0;
    }
    const purr_client_status is = purr_session_status_of(s).client;
    MUST(is.state == PURR_SESSION_CONNECTED);
    uint32_t wrong = 0, said = 0;
    for (uint32_t t = 0; t < room.tick; t++) {
        said += room.said[t];
        wrong += room.said[t] && room.hashes[t] != hashes[t];
    }
    printf("room   %-6s %2u players, %5u bodies:", names[plays], players, bodies);
    say("player", times);
    printf("  again %.2f a tick  sent %.1f kB/s  another world in %u of %u ticks  world %016" PRIx64 "\n",
        (double)(is.again_ticks - again) / (is.verified_tick - ran), (double)room.sent / 1e3 / (FRAMES / 60.0), wrong, said, hashes[room.tick - 1u]);
    purr_session_destroy(s);
    purr_world_free(&truth);
}
#endif

#ifdef MOVES
// What the engine asks of the game for each input it keeps
static void asked(void)
{
    enum { TIMES = 2000000 };
    static uint8_t sink[8];
    for (int moves = 0; moves < 2; moves++) {
        Controls in, given;
        plays = moves ? LOOKS : WALKS;
        play(1, 3, &in);
        uint32_t same = 0;
        const uint64_t t0 = purr_time_now_ns();
        for (int i = 0; i < TIMES; i++) {
            memcpy(&given, &in, sizeof given);
            given.weapon += i & 1;
            same += purr_game_api.spend_input(&given);
            sink[i & 7] ^= (uint8_t)given.weapon;
        }
        const uint64_t t1 = purr_time_now_ns();
        printf("spend_input, %s: %.1f ns (%u)\n", moves ? "of one that moves" : "of one that doesn't", (double)(t1 - t0) / TIMES, same + sink[0] % 2u);
    }
}
#endif

int main(const int count, char **arguments)
{
    const char *where = count > 1 ? arguments[1] : NULL, *what = count > 2 ? arguments[2] : NULL;
    const uint32_t players = count > 3 ? (uint32_t)strtoul(arguments[3], NULL, 10) : 0u;
    const uint32_t bodies = count > 4 ? (uint32_t)strtoul(arguments[4], NULL, 10) : 2000u;
    MUST(players <= MOST);
#ifdef MOVES
    if (!where || !strcmp(where, "asked")) asked();
    const does last = DOES;
#else
    const does last = LOOKS;
#endif
    for (int k = 0; k < 2; k++) {
        const uint32_t n = players ? players : k ? 64u : 16u;
        for (plays = STILL; plays < last; plays++) {
            if (what && strcmp(what, names[plays])) continue;
            if (!where || !strcmp(where, "served")) served(n, bodies);
#ifndef HIDDEN
            if (!where || !strcmp(where, "room")) in_room(n, bodies);
#endif
            fflush(stdout);
        }
        if (players) break;
    }
    return 0;
}
