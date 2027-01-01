#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/session.h"
#include "purr/sha256.h"
#include "purr_test.h"

// late_spawn.purr over a network, three frames a tick: the first client watches what the second one's presses spawn. With a
// server, and in a Consensus room, whose relay is here too

typedef struct machine {
    purr_local local;
    purr_views views;
    purr_client *client;
    purr_session *session; // In a room, in place of a client
    bool shoots, restless;
    uint32_t corrections, in_place;
} machine;

static void sample(void *user, const uint32_t tick, void *input)
{
    const machine *m = user;
    *(Controls *)input = (Controls){.fire = m->shoots && tick % 40u < 3u, .noise = m->restless ? (int32_t)(tick * 7u % 5u) : 0};
}

static void correct(void *user, const purr_view_correction *correction)
{
    machine *m = user;
    m->corrections++;
    purr_local_correct(&m->local, correction);
}

typedef struct shown {
    int balls;       // How many there were to watch
    int late;        // ...that had come a way by the frame they were first drawn in
    float began;     // The farthest from where it was made that a ball was first drawn
    float turned, stone, pebble;
    float back;      // The farthest one went back from a frame to the next
    float left;      // The farthest one was from where it is, a quarter of a second after
    float jumps;     // The farthest what jumps was from where it is
    float moved;
    float lurker;    // The same of what nobody sees at first, once it's revealed
    int revealed;    // How many came after they had been hidden
    uint32_t corrections;
} shown;

static float most(const float a, const float b) { return a > b ? a : b; }

static void frame(machine *m, const double now)
{
    purr_local_age_views(&m->local, 1.0f / 180.0f, m->session ? purr_session_ease_seconds(m->session) : purr_client_ease_seconds(m->client));
    if (m->session) purr_session_update(m->session, now);
    else purr_client_update(m->client, now);
    const purr_view_worlds v = m->session ? purr_session_view(m->session) : purr_client_view(m->client);
    purr_local_frame_time(&m->local, 1.0f / 180.0f);
    m->local.Seen.balls = m->local.Seen.lurkers = 0;
    m->local.Seen.lurker = 0;
    if (!v.current) return;
    purr_frame(v.current, v.previous, v.alpha, v.verified, v.verified_previous, v.verified_alpha, &m->local, &m->views);
    if (m->session) purr_session_mark_presented(m->session);
    else purr_client_mark_presented(m->client);
}

typedef struct watched {
    purr_entity ball;
    float was;
    int frames, lurkers;
} watched;

static void watch(watched *w, shown *out, const Seen *s, const int f)
{
    if (f < 400 || !s->balls) return;
    if (!purr_entity_equal(s->ball, w->ball)) {
        w->ball = s->ball;
        w->frames = 0;
        if (f > 420) out->balls++; // (There was one already, otherwise)
        if (f > 420 && out->balls) {
            out->late += s->plain > 1.5f;
            out->began = most(out->began, s->at.x);
            out->turned = most(out->turned, 2.0f * acosf(fabsf(s->turn.value.w) < 1 ? fabsf(s->turn.value.w) : 1));
            out->stone = most(out->stone, s->stone);
            out->pebble = most(out->pebble, s->pebble);
        }
    } else if (out->balls) {
        out->back = most(out->back, w->was - s->at.x);
    }
    w->was = s->at.x;
    w->frames++;
    out->lurker = most(out->lurker, s->lurker);
    out->revealed += s->lurkers > w->lurkers && s->lurkers < s->balls;
    w->lurkers = s->lurkers;
    if (!out->balls) return;
    if (w->frames > 45) out->left = most(out->left, fabsf(s->at.x - s->plain));
    out->jumps = most(out->jumps, fabsf(s->jumps - s->plain));
    if (s->plain > 1) out->jumps = most(out->jumps, fabsf(s->jumped - s->plain));
    if (s->plain > 1) out->moved = most(out->moved, fabsf(s->moved + 100 - s->plain));
}

static void say(const char *where, const uint32_t watcher, const bool restless, const double latency, const shown *out)
{
    printf("  %s: watcher %u restless %d latency %.3f: %d balls, %d late, began %.3f turned %.3f stone %.3f pebble %.3f, back %.4f left %.5f jumps %.4f moved %.4f lurker %.4f revealed %d, %u corrections\n",
           where, watcher, restless, latency, out->balls, out->late, (double)out->began, (double)out->turned, (double)out->stone, (double)out->pebble,
           (double)out->back, (double)out->left, (double)out->jumps, (double)out->moved, (double)out->lurker, out->revealed, (unsigned)out->corrections);
}

// What the one of `watcher` drew: 0 is the one who watches, 1 who shoots
static shown play(const uint32_t watcher, const bool restless, const double latency)
{
    static machine machines[2];
    memset(machines, 0, sizeof machines);
    double now = 0;
    purr_loopback *net = purr_loopback_create(71);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = latency});
    purr_server *server = purr_server_create(
        &(purr_server_desc){.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}}, now);
    PURR_CHECK(server);
    for (uint32_t i = 0; i < 2u; i++) {
        purr_local_init(&machines[i].local);
        machines[i].shoots = i == 1u;
        machines[i].restless = restless;
        machines[i].client = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2u + i),
            .server = purr_loopback_address(1), .sample = sample, .user = &machines[i], .lead = 2, .correct_views = correct}, now);
        PURR_CHECK(machines[i].client);
    }
    shown out = {0};
    machine *const m = &machines[watcher];
    watched w = {0};
    for (int f = 1; f <= 1500; f++) {
        now = (double)f / 180.0;
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        frame(&machines[0], now);
        frame(&machines[1], now);
        watch(&w, &out, &m->local.Seen, f);
    }
    out.corrections = m->corrections;
    for (uint32_t i = 0; i < 2u; i++) {
        const purr_client_status status = purr_client_status_of(machines[i].client);
        PURR_CHECK(status.state == PURR_SESSION_CONNECTED && !status.resyncs && !status.world_resends);
        purr_client_destroy(machines[i].client);
        purr_local_free(&machines[i].local);
    }
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    say("server", watcher, restless, latency, &out);
    return out;
}

#ifndef HIDDEN // A room hides nothing

enum { ROOM_TICKS = 520, ROOM_LEAD = 9, ROOM_ROW = 200 };

typedef struct told {
    uint32_t size;
    double due;
    uint8_t bytes[ROOM_ROW + 64];
} told;

typedef struct seat {
    uint32_t slot, in_from, in_count;
    told in[ROOM_TICKS + 8];
    uint8_t inputs[ROOM_TICKS + 64][64], sizes[ROOM_TICKS + 64];
    bool here;
} seat;

static struct {
    seat seats[2];
    uint32_t tick;
    double now, latency;
    uint8_t chain[32];
} room;

static void tell(seat *p, const double due, const void *bytes, const uint32_t size)
{
    PURR_REQUIRE(p->in_count < ROOM_TICKS + 8u && size <= sizeof p->in->bytes);
    told *t = &p->in[p->in_count++];
    t->size = size;
    t->due = due;
    memcpy(t->bytes, bytes, size);
}

static void seat_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    (void)to;
    seat *p = self;
    const uint8_t *bytes = data;
    purr_reader r = {bytes, size, 1, false};
    const uint32_t number = size >= 5u ? purr_read_u32(&r) : 0;
    if (bytes[0] == 0x10 && size > 5u && size - 5u <= sizeof p->inputs[0]) {
        if (number < room.tick || number >= ROOM_TICKS + 64u) return;
        memcpy(p->inputs[number], bytes + 5, size - 5u);
        p->sizes[number] = (uint8_t)(size - 5u);
    } else if (bytes[0] == 0x15) { // It has all there was before it came: nothing
        uint8_t out[38];
        purr_writer w = {out, sizeof out, 0, false, false};
        purr_write_u8(&w, 0x87);
        purr_write_u32(&w, 0);
        purr_write_bytes(&w, room.chain, 32);
        purr_write_u8(&w, 1);
        tell(p, 0, out, w.size);
    }
}

static uint32_t seat_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    seat *p = self;
    if (p->in_from == p->in_count || p->in[p->in_from].due > room.now || p->in[p->in_from].size > capacity) return 0;
    const told *t = &p->in[p->in_from++];
    memcpy(data, t->bytes, t->size);
    *from = purr_loopback_address(1);
    return t->size;
}

static void seat_close(void *self) { ((seat *)self)->here = false; }

static void enter(machine *m, const uint32_t slot)
{
    seat *p = &room.seats[slot];
    p->slot = slot;
    p->here = true;
    m->session = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = sample, .user = m, .correct_views = correct});
    purr_session_join_consensus(m->session, (purr_transport){.self = p, .send = seat_send, .receive = seat_receive, .close = seat_close},
                                purr_loopback_address(1), NULL, 0);
    uint8_t bytes[80];
    purr_writer w = {bytes, sizeof bytes, 0, false, false};
    purr_write_bytes(&w, (const uint8_t[]){0x80, 3, 2, (uint8_t)slot}, 4);
    purr_write_u32(&w, 87);
    purr_write_u32(&w, 216000);
    purr_write_u32(&w, 60);
    purr_write_u32(&w, 0);
    purr_write_bytes(&w, room.chain, 32);
    purr_write_u32(&w, 0);
    purr_write_u8(&w, 254);
    purr_write_u8(&w, 1);
    tell(p, 0, bytes, w.size);
}

// What everyone sent for the tick goes to everyone, and is there `latency` later
static void close_tick(void)
{
    uint8_t linked[32 + ROOM_ROW], row[1 + ROOM_ROW] = {0x82};
    purr_writer w = {row + 1, ROOM_ROW, 0, false, false};
    uint8_t late = 0;
    for (uint32_t i = 0; i < 2u; i++) late |= (uint8_t)(!room.seats[i].sizes[room.tick] << i);
    purr_write_varint(&w, room.tick);
    purr_write_u8(&w, (uint8_t)((room.tick ? 0u : 1u) | (late ? 2u : 0u)));
    if (!room.tick) {
        purr_write_varint(&w, 2);
        purr_write_bytes(&w, (const uint8_t[]){0, 0, 0, 1}, 4);
    }
    if (late) purr_write_u8(&w, late);
    for (uint32_t i = 0; i < 2u; i++) {
        if (late >> i & 1u) continue;
        purr_write_u8(&w, room.seats[i].sizes[room.tick]);
        purr_write_bytes(&w, room.seats[i].inputs[room.tick], room.seats[i].sizes[room.tick]);
    }
    PURR_REQUIRE(!w.overflow);
    memcpy(linked, room.chain, 32);
    memcpy(linked + 32, row + 1, w.size);
    purr_sha256_of(linked, 32u + w.size, room.chain);
    for (uint32_t i = 0; i < 2u; i++) tell(&room.seats[i], room.now + room.latency, row, w.size + 1u);
    room.tick++;
}

static shown play_room(const uint32_t watcher, const bool restless, const double latency)
{
    static machine machines[2];
    memset(machines, 0, sizeof machines);
    memset(&room, 0, sizeof room);
    room.latency = latency;
    for (uint32_t i = 0; i < 2u; i++) {
        purr_local_init(&machines[i].local);
        machines[i].shoots = i == 1u;
        machines[i].restless = restless;
        enter(&machines[i], i);
    }
    shown out = {0};
    watched w = {0};
    for (int f = 1; f <= 1500; f++) {
        room.now = (double)f / 180.0;
        if (f % 3 == 0 && f > 3 * ROOM_LEAD) close_tick();
        frame(&machines[0], room.now);
        frame(&machines[1], room.now);
        watch(&w, &out, &machines[watcher].local.Seen, f);
    }
    out.corrections = machines[watcher].corrections;
    for (uint32_t i = 0; i < 2u; i++) {
        PURR_CHECK(room.seats[i].here && purr_session_status_of(machines[i].session).client.state == PURR_SESSION_CONNECTED);
        purr_session_destroy(machines[i].session);
        purr_local_free(&machines[i].local);
    }
    say("room", watcher, restless, latency, &out);
    return out;
}

#endif

static void check_rest(const shown s)
{
    PURR_CHECK(s.back < 0.001f);
    PURR_CHECK(s.left < 0.01f);
    PURR_CHECK(s.jumps < 0.01f);
    PURR_CHECK(s.lurker < 0.01f);
}

static void check_watched(const shown s)
{
    PURR_CHECK(s.balls >= 8 && s.late == s.balls);
    // What it went since the frame before, a third of a tick
    PURR_CHECK(s.began < 0.1f && s.turned < 0.01f && s.stone < 0.1f && s.pebble < 0.02f);
    PURR_CHECK(s.moved < 0.01f);
    check_rest(s);
}

// Where the match hides what a press makes too, its tick can't run here: the world after it comes whole, a few ticks on, and
// it's drawn from where it was in that
static void check_far_watched(const shown s)
{
#ifdef HIDDEN
    PURR_CHECK(s.balls >= 8 && s.late == s.balls);
    PURR_CHECK(s.began < 1.3f && s.turned < 0.13f && s.stone < 1.3f && s.pebble < 0.26f);
    PURR_CHECK(s.revealed >= 8);
    check_rest(s);
#else
    check_watched(s);
#endif
}

PURR_TEST(what_another_player_spawns_is_drawn_from_where_it_began)
{
    check_watched(play(0, false, 0.06));
    check_far_watched(play(0, false, 0.115));
}

// Every guess is wrong: the ticks in between run in one world, whose snapshots aren't kept
PURR_TEST(and_where_every_tick_is_corrected)
{
    check_watched(play(0, true, 0.06));
    check_far_watched(play(0, true, 0.115));
}

PURR_TEST(what_a_player_spawns_itself_is_drawn_as_it_was)
{
    const shown s = play(1, true, 0.1);
    PURR_CHECK(s.balls >= 8 && !s.late);
    PURR_CHECK(s.left < 0.0001f && s.back < 0.001f && s.jumps < 0.0001f);
}

#ifndef HIDDEN
PURR_TEST(in_a_room_too_it_is_drawn_from_where_it_began)
{
    check_watched(play_room(0, false, 0.115));
    check_watched(play_room(0, true, 0.115));
}
#endif
