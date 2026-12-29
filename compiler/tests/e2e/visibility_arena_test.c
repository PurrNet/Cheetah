#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/time.h"
#include "purr_test.h"

// What hiding the far of a busy match costs: the public prediction benchmark's arena, in which bots chase, push and
// shoot whoever is nearest, each player sent only the actors within some tiles of its own. Its game is C#
// (compiler/csharp/tests/identity-arena-sight), the same rules every solution plays there. What a player is shown is
// touched all the time by what it isn't, so its machine can't work the match out alone: the hard case for a match that
// goes by inputs, where visibility_traffic's bots hardly meet across the edge of sight.
//
// A dedicated server and its players play over a loopback network in made-up time: bytes are the same on every machine.
//   PURR_ARENA="<players> <actors> <sight, in tiles, 0: all> <round trip, ms> <loss, %> <seconds>"   that match alone
// tools/bench_visibility.mjs plays many at once and compares them with another build's.

#define MOST 64
#define FIELDS (sizeof(PredictionBench_ArenaActor) / 4u + 3u * (sizeof(PredictionBench_ArenaShot) / 4u))
enum { KIND_WELCOME = 0, KIND_CHUNK = 4, KIND_SERVER = 6, KIND_SPARE = 14, KINDS = 16 }; // engine/src/session.c, MSG_*

typedef struct wire {
    purr_transport inner;
    uint64_t bytes[KINDS], datagrams[KINDS];
} wire;

static void wire_send(void *self, purr_address to, const void *data, uint32_t size)
{
    wire *w = self;
    const uint8_t *bytes = data;
    const uint32_t kind = size >= 3u && (bytes[2] & 0x80u) ? bytes[2] & 0x0Fu : 0u;
    w->bytes[kind] += size;
    w->datagrams[kind]++;
    w->inner.send(w->inner.self, to, data, size);
}
static uint32_t wire_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    wire *w = self;
    return w->inner.receive(w->inner.self, from, data, capacity);
}
static void wire_close(void *self) { wire *w = self; if (w->inner.close) w->inner.close(w->inner.self); }

static purr_transport wired(wire *w, purr_loopback *net, const uint32_t number)
{
    *w = (wire){.inner = purr_loopback_endpoint(net, number)};
    return (purr_transport){.self = w, .send = wire_send, .receive = wire_receive, .close = wire_close};
}

typedef struct machine {
    purr_client *client;
    purr_local local;
    purr_event_log log;
    purr_views views;
    wire wire;
    uint32_t who;
} machine;

// ArenaRules.Hash and Scripted: what the public benchmark's players press, a new command every tick
static int32_t rules_hash(const int32_t a, const int32_t b)
{
    uint32_t h = (uint32_t)a * 73856093u ^ (uint32_t)b * 19349663u;
    h ^= h >> 13 & 0x7ffffu;
    h *= 1274126177u;
    h ^= h >> 16 & 0xffffu;
    return (int32_t)(h & 0x7fffffffu);
}

static void sample(void *user, const uint32_t tick, void *input)
{
    const machine *m = user;
    const int32_t h = rules_hash((int32_t)m->who + 1000, (int32_t)tick / 24);
    *(PredictionBench_DriveInput *)input = (PredictionBench_DriveInput){.sequence = (int32_t)tick + 1, .x = h & 15, .z = h >> 4 & 1};
}

typedef struct scenario {
    int players, actors, sight; // Sight: tiles, 0 for all of them
    double round_trip, loss, seconds;
    double down, up; // The most bytes a second a player may take and send, 0: only measured
} scenario;

typedef struct result {
    double down, up, frames, repairs, welcomes;  // Bytes a second, for one player (repairs: chunks and spares of them)
    double datagrams;
    double taken, again;                         // Repairs taken and predicted ticks run again, a second
    double lag, lag_most;                        // Ticks from the server's to the last its player's machine confirmed
    double seen, arrived;                        // Actors a player is sent, and how many come into its sight a second
    double off, missing;                         // What its machine showed of them (shown_tick), against the match as it came
                                                 // out: metres from their place, and the share it didn't have at all
    double snapshots, whole;                     // What a sender of states would send of them (snapshot_bits)
    double server_ms, client_ms;                 // Time a second of the match takes the server, and one player
    uint32_t resyncs, resends;
} result;

// What a sender of states pays at the least for the actors a player sees: each tick, against the state of the tick
// before as if every one arrived, a bit for each actor, one for each field of a changed one, and the change in as few
// bits as an Exp-Golomb code has for it. No header, no acknowledgement, nothing lost: nobody sends less than this by
// sending states. `whole`: every field of every actor as it is, as those that don't compare do.
static uint32_t golomb_bits(const uint32_t difference)
{
    const int32_t d = (int32_t)difference;
    uint64_t v = d < 0 ? (uint64_t)-(int64_t)d * 2u : (uint64_t)d * 2u + 1u; // From 1 on
    uint32_t bits = 1u;
    while (v >>= 1) bits += 2u;
    return bits;
}

static uint32_t snapshot_bits(const int32_t *now, const int32_t *was)
{
    if (was && memcmp(now, was, FIELDS * 4u) == 0) return 1u;
    uint32_t bits = 1u + (uint32_t)FIELDS;
    for (uint32_t i = 0; i < FIELDS; i++) {
        const uint32_t difference = (uint32_t)now[i] - (was ? (uint32_t)was[i] : 0u);
        if (difference) bits += golomb_bits(difference);
    }
    return was ? bits : bits + 32u; // One that comes into sight: which it is, too
}

// Where a player's machine showed each actor at a tick it ran ahead to, kept until the server has run that tick
#define SHOWN_TICKS 128
#define UNITS 512.0 // To a metre (ArenaRules)
typedef struct shown_tick {
    uint32_t tick;
    int32_t (*at)[2]; // INT32_MIN: it had no such actor
} shown_tick;

static void show_tick(shown_tick *to, const purr_world *world, const uint32_t tick, const int actors)
{
    to->tick = tick;
    for (int a = 0; a < actors; a++) to->at[a][0] = to->at[a][1] = INT32_MIN;
    for (uint32_t i = 0; i < world->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world->entities, i);
        if (!purr_entity_alive(&world->entities, e) || !purr_has_PredictionBench_ArenaPawn(world, e)) continue;
        const PredictionBench_ArenaPawn pawn = purr_get_PredictionBench_ArenaPawn(world, e);
        if (pawn.index < 0 || pawn.index >= actors) continue;
        to->at[pawn.index][0] = pawn.actor.x;
        to->at[pawn.index][1] = pawn.actor.z;
    }
}

static void play(const scenario *c, result *out)
{
    result r = {0};
    const int players = c->players;
    machine *m = calloc((size_t)players, sizeof *m);
    int32_t *had = calloc((size_t)c->actors * FIELDS, 4), *now_has = calloc((size_t)c->actors * FIELDS, 4);
    uint8_t *saw = calloc((size_t)players * (size_t)c->actors, 1);
    PURR_REQUIRE(m && had && now_has && saw);
    int machine_of[MOST] = {0};
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(20261229);
    // An uneven network: a tenth of the way more, at most
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = c->round_trip * 0.5 * 0.9,
                                                            .jitter = c->round_trip * 0.5 * 0.1, .loss = c->loss});
    static wire server_wire;
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
        .transports = {wired(&server_wire, net, 1)}}, now);
    PURR_REQUIRE(server);
    for (int i = 0; i < players; i++) {
        m[i].who = (uint32_t)i;
        m[i].log.taken = true;
        purr_local_init(&m[i].local);
        m[i].local.Start = (Start){.players = players, .actors = c->actors, .sight = c->sight};
        m[i].client = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
            .transport = wired(&m[i].wire, net, (uint32_t)i + 2u), .server = purr_loopback_address(1),
            .sample = sample, .user = &m[i], .lead = 2, .events = &m[i].log}, now);
        PURR_REQUIRE(m[i].client);
    }
    const int settle = 360 + (int)(c->round_trip * 600.0), ticks = (int)(c->seconds * 60.0);
    wire before_server = {0}, *before = calloc((size_t)players, sizeof *before);
    purr_client_status *was = calloc((size_t)players, sizeof *was);
    shown_tick *shown = calloc((size_t)players * SHOWN_TICKS, sizeof *shown);
    PURR_REQUIRE(before && was && shown);
    for (int i = 0; i < players * SHOWN_TICKS; i++) {
        shown[i].at = calloc((size_t)c->actors, sizeof *shown[i].at);
        PURR_REQUIRE(shown[i].at);
    }
    double snapshot_bits_all = 0, seen_all = 0, arrived_all = 0, off_all = 0, compared = 0, missing_all = 0, shown_all = 0;
    for (int tick = 0; tick < settle + ticks; tick++) {
        if (tick == settle) {
            before_server = server_wire;
            for (int i = 0; i < players; i++) before[i] = m[i].wire, was[i] = purr_client_status_of(m[i].client);
        }
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        const uint64_t began = purr_time_now_ns();
        for (int i = 0; i < players; i++) purr_client_update(m[i].client, now);
        const uint64_t between = purr_time_now_ns();
        purr_server_update(server, now);
        if (tick >= settle) {
            r.client_ms += (double)(between - began) / 1e6 / (c->seconds * players);
            r.server_ms += (double)(purr_time_now_ns() - between) / 1e6 / c->seconds;
        }
        // The server's match as this tick left it: who sees which actor, and what of it is another than a tick ago
        const purr_world *match = purr_server_world(server);
        for (uint32_t i = 0; i < match->entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&match->entities, i);
            if (!purr_entity_alive(&match->entities, e) || !purr_has_PredictionBench_ArenaPawn(match, e)) continue;
            const PredictionBench_ArenaPawn pawn = purr_get_PredictionBench_ArenaPawn(match, e);
            // Whose it is: actors are the players' in the order they were ready, which isn't the machines'
            for (int i = 0; pawn.index < players && purr_has_Owner(match, e) && i < players; i++)
                if (purr_player_equal(purr_get_Owner(match, e).player, purr_client_status_of(m[i].client).player)) machine_of[pawn.index] = i;
            int32_t *fields = now_has + (size_t)pawn.index * FIELDS;
            memcpy(fields, &pawn.actor, sizeof pawn.actor);
            memcpy(fields + sizeof pawn.actor / 4u, &pawn.shot0, sizeof pawn.shot0);
            memcpy(fields + (sizeof pawn.actor + sizeof pawn.shot0) / 4u, &pawn.shot1, sizeof pawn.shot1);
            memcpy(fields + (sizeof pawn.actor + 2u * sizeof pawn.shot0) / 4u, &pawn.shot2, sizeof pawn.shot2);
        }
        for (int p = 0; p < players; p++) {
            const uint32_t ran = purr_server_tick(server);
            const shown_tick *of_tick = &shown[machine_of[p] * SHOWN_TICKS + (int)(ran % SHOWN_TICKS)];
            const bool was_shown = tick >= settle && of_tick->tick == ran;
            for (int a = 0; a < c->actors; a++) {
                const int32_t *of = now_has + (size_t)a * FIELDS, *mine = now_has + (size_t)p * FIELDS;
                const int32_t dx = abs(of[0] - mine[0]), dz = abs(of[1] - mine[1]);
                const bool sees = c->sight == 0 || (dx > dz ? dx : dz) <= c->sight * 1024;
                uint8_t *known = &saw[(size_t)p * (size_t)c->actors + (size_t)a];
                if (sees && tick >= settle) {
                    seen_all++;
                    arrived_all += !*known;
                    snapshot_bits_all += snapshot_bits(of, *known ? had + (size_t)a * FIELDS : NULL);
                }
                if (sees && was_shown) {
                    shown_all++;
                    if (of_tick->at[a][0] == INT32_MIN) missing_all++;
                    else {
                        off_all += hypot((double)of_tick->at[a][0] - of[0], (double)of_tick->at[a][1] - of[1]) / UNITS;
                        compared++;
                    }
                }
                *known = sees;
            }
        }
        memcpy(had, now_has, (size_t)c->actors * FIELDS * 4u);
        for (int i = 0; i < players; i++) {
            const purr_client_status status = purr_client_status_of(m[i].client);
            if (tick >= settle) {
                const double lag = (double)purr_server_tick(server) - (double)status.verified_tick;
                r.lag += lag / ((double)ticks * players);
                if (lag > r.lag_most) r.lag_most = lag;
            }
            purr_local_set_session(&m[i].local, status.state, status.player, 0, false, false, "");
            const purr_view_worlds view = purr_client_view(m[i].client);
            purr_local_events(&m[i].local, &m[i].log);
            // (Each tick as it was first shown: what the player saw, not what it was corrected to later)
            shown_tick *first = &shown[(uint32_t)i * SHOWN_TICKS + status.predicted_tick % SHOWN_TICKS];
            if (view.current && status.predicted_tick > purr_server_tick(server) && first->tick != status.predicted_tick)
                show_tick(first, view.current, status.predicted_tick, c->actors);
            if (view.current) purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous,
                view.verified_alpha, &m[i].local, &m[i].views);
            uint32_t size = 0;
            for (const uint8_t *bytes; status.state == PURR_SESSION_CONNECTED
                     && (bytes = purr_local_command(&m[i].local, 0, &size)) != NULL;) {
                PURR_CHECK(purr_client_send_command(m[i].client, bytes, size));
                purr_local_command_sent(&m[i].local, 0);
            }
        }
    }
    const double each = c->seconds * players;
    for (int k = 0; k < KINDS; k++) {
        const double sent = (double)(server_wire.bytes[k] - before_server.bytes[k]) / each;
        r.down += sent;
        r.datagrams += (double)(server_wire.datagrams[k] - before_server.datagrams[k]) / each;
        if (k == KIND_SERVER) r.frames = sent;
        if (k == KIND_CHUNK || k == KIND_SPARE) r.repairs += sent;
        if (k == KIND_WELCOME) r.welcomes = sent;
        for (int i = 0; i < players; i++) r.up += (double)(m[i].wire.bytes[k] - before[i].bytes[k]) / each;
    }
    r.seen = seen_all / ((double)ticks * players);
    r.arrived = arrived_all / each;
    r.off = off_all / (compared > 0 ? compared : 1.0);
    r.missing = missing_all / (shown_all > 0 ? shown_all : 1.0);
    PURR_CHECK(shown_all > 0);
    r.snapshots = snapshot_bits_all / 8.0 / each;
    r.whole = seen_all * (double)FIELDS * 4.0 / each;
    const purr_world *match = purr_server_world(server);
    PURR_CHECK(match->PredictionBench_ArenaStatics.Actors == c->actors);
    PURR_CHECK(match->PredictionBench_ArenaStatics.Tick > (int32_t)(settle + ticks) / 2); // One step a tick, once it began
    PURR_CHECK(match->PredictionBench_ArenaStatics.Tick <= (int32_t)purr_server_tick(server));
    for (int i = 0; i < players; i++) {
        const purr_client_status status = purr_client_status_of(m[i].client);
        PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
        r.taken += (double)(status.repairs - was[i].repairs) / each;
        r.again += (double)(status.again_ticks - was[i].again_ticks) / each;
        r.resyncs += status.resyncs;
        r.resends += status.world_resends - was[i].world_resends;
        purr_client_destroy(m[i].client);
        purr_event_log_free(&m[i].log);
        purr_local_free(&m[i].local);
    }
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    free(m);
    free(had);
    free(now_has);
    free(saw);
    free(before);
    free(was);
    for (int i = 0; i < players * SHOWN_TICKS; i++) free(shown[i].at);
    free(shown);
    *out = r;
}

static void show(const scenario *c, const result *r)
{
    printf("{\"players\":%d,\"actors\":%d,\"sight\":%d,\"rtt\":%.0f,\"loss\":%.1f,\"down\":%.0f,\"up\":%.0f,\"frames\":%.0f,"
           "\"repairs\":%.0f,\"welcomes\":%.0f,\"datagrams\":%.1f,\"taken\":%.2f,\"again\":%.1f,\"lag\":%.2f,\"lagMost\":%.0f,"
           "\"off\":%.4f,\"missing\":%.4f,\"seen\":%.1f,\"arrived\":%.2f,\"snapshots\":%.0f,\"whole\":%.0f,\"resends\":%u,\"serverMs\":%.2f,\"clientMs\":%.2f}\n",
           c->players, c->actors, c->sight, c->round_trip * 1000.0, c->loss * 100.0, r->down, r->up, r->frames, r->repairs,
           r->welcomes, r->datagrams, r->taken, r->again, r->lag, r->lag_most, r->off, r->missing, r->seen, r->arrived, r->snapshots, r->whole,
           r->resends, r->server_ms, r->client_ms);
    fflush(stdout);
}

PURR_TEST(visibility_arena)
{
    const char *asked = getenv("PURR_ARENA");
    if (asked && *asked) {
        scenario c = {0};
        PURR_REQUIRE(sscanf(asked, "%d %d %d %lf %lf %lf", &c.players, &c.actors, &c.sight, &c.round_trip, &c.loss, &c.seconds) == 6);
        PURR_REQUIRE(c.players > 0 && c.players <= MOST && c.actors >= c.players && c.seconds > 0.0);
        c.round_trip /= 1000.0;
        c.loss /= 100.0;
        result r;
        play(&c, &r);
        show(&c, &r);
        PURR_CHECK(r.resyncs == 0);
        return;
    }
    const scenario cases[] = {
        {4, 128, 8, 0.06, 0.0, 5, 11100, 3400},
        {4, 128, 8, 0.06, 0.02, 5, 13700, 3570},
        {4, 128, 0, 0.06, 0.0, 5, 4210, 1535},
    };
    for (uint32_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        result r;
        play(&cases[i], &r);
        show(&cases[i], &r);
        PURR_CHECK(r.resyncs == 0);
        PURR_CHECK(cases[i].down == 0.0 || r.down <= cases[i].down);
        PURR_CHECK(cases[i].up == 0.0 || r.up <= cases[i].up);
    }
}
