#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/time.h"
#include "purr_test.h"

// What a match that can hide state sends its players, beside what the same match sends with no visibility in it
// (visibility_traffic.purr, built with each of visibility_traffic_open, _seen and _part). A dedicated server and
// PLAYERS clients play it over a loopback network in made-up time, so a run's bytes are the same on every machine;
// each case prints a line of them.

#define PLAYERS 4
#define TICKS 1200   // Measured, after SETTLE ticks
#define SETTLE 360

// The protocol's message types (engine/src/session.c), as a connected datagram's third byte has them
enum { KIND_CHUNK = 4, KIND_CLIENT = 5, KIND_SERVER = 6, KIND_SPARE = 14, KINDS = 16 };

typedef struct wire {
    purr_transport inner;
    uint64_t bytes[KINDS], datagrams;
} wire;

static void wire_send(void *self, purr_address to, const void *data, uint32_t size)
{
    wire *w = self;
    const uint8_t *bytes = data;
    if (size >= 3u) w->bytes[(bytes[2] & 0x80u) ? (bytes[2] & 0x0Fu) : 0u] += size;
    w->datagrams++;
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

// What the server's ticks recorded for the players' local handlers, as it is before anything packs it
static uint64_t journal_bytes, journal_records, journal_causes;

static void journaled_tick(void *w, const purr_jobs *jobs, purr_event_log *logs, purr_event_log *all)
{
    purr_game_api.tick_client_events(w, jobs, logs, all);
    for (uint32_t player = 0; player < PLAYERS; player++) {
        journal_bytes += logs[player].size;
        journal_records += logs[player].count;
        for (uint32_t at = 0; at < logs[player].size;) {
            const purr_heard *heard = purr_event_log_next(&logs[player], &at);
            journal_causes += heard->event == PURR_HEARD_DESTROYED_CAUSE;
        }
    }
}

// Each player holds a direction for a third of a second or so, and shoots at times
static void sample(void *user, const uint32_t tick, void *input)
{
    const uint32_t turn = (tick / 20u + *(const uint32_t *)user * 3u) * 2654435761u;
    const float x[4] = {1.0f, -1.0f, 0.0f, 0.0f}, y[4] = {0.0f, 0.0f, 1.0f, -1.0f};
    *(Controls *)input = (Controls){.move = {x[turn >> 30], y[turn >> 30]}, .fire = (turn >> 27 & 3u) == 0u};
}

typedef struct scenario {
    const char *name;
    int bots, fire_every, waits;
    int boost_every;       // Ticks between a player's commands, or 0: none
    double loss;
    bool aloud;            // A bot's shot is an event of the match, which everyone hears, and not of the bot
    uint32_t most[3];      // The most bytes a second it may send a player: open, seen, part (VISIBILITY_TRAFFIC)
} scenario;

typedef struct result {
    double down, down_frames, down_repairs, up; // Bytes a second, for one player
    double datagrams;                           // ...the server sent it a second
    double journal;                             // ...of what the server's ticks recorded for it
    double records, causes;                     // ...how many records, and how many of them destructions
    double repairs, again;                      // Repairs taken and predicted ticks run again, a second
    double server_ms, client_ms;                // Time the server takes for a second of the match, and one player
    uint32_t resyncs, resends;
    int32_t bots, hits;
    int32_t fired, struck, sure_struck;         // What the first player's local handlers heard
    int32_t shots;                              // Alive at the end
} result;

typedef struct machine {
    purr_client *client;
    purr_local local;
    purr_event_log log;
    purr_views views;
    wire wire;
    uint32_t who;
} machine;

static void play(const scenario *c, result *out)
{
    *out = (result){0};
    static machine m[PLAYERS];
    memset(m, 0, sizeof m);
    purr_game game = purr_game_api;
    if (game.tick_client_events) game.tick_client_events = journaled_tick;
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(20261222);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03, .jitter = 0.004, .loss = c->loss});
    static wire server_wire;
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &game, .tick_rate = 60,
        .transports = {wired(&server_wire, net, 1)}}, now);
    PURR_REQUIRE(server);
    for (uint32_t i = 0; i < PLAYERS; i++) {
        m[i].who = i;
        m[i].log.taken = true;
        purr_local_init(&m[i].local);
        m[i].client = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
            .transport = wired(&m[i].wire, net, i + 2u), .server = purr_loopback_address(1),
            .sample = sample, .user = &m[i].who, .lead = 2, .events = &m[i].log}, now);
        PURR_REQUIRE(m[i].client);
    }
    m[0].local.Asked = (Asked){.arrange = true, .bots = c->bots, .fireEvery = c->fire_every, .waits = c->waits,
                                 .aloud = c->aloud};
    wire before_server = {0}, before[PLAYERS] = {0};
    purr_client_status was[PLAYERS] = {0};
    uint64_t was_journal = 0, was_records = 0, was_causes = 0;
    result r = {0};
    for (int tick = 0; tick < SETTLE + TICKS; tick++) {
        if (tick == SETTLE) {
            before_server = server_wire;
            was_journal = journal_bytes, was_records = journal_records, was_causes = journal_causes;
            for (int i = 0; i < PLAYERS; i++) before[i] = m[i].wire, was[i] = purr_client_status_of(m[i].client);
        }
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        const uint64_t began = purr_time_now_ns();
        for (int i = 0; i < PLAYERS; i++) purr_client_update(m[i].client, now);
        const uint64_t between = purr_time_now_ns();
        purr_server_update(server, now);
        if (tick >= SETTLE) {
            r.client_ms += (double)(between - began) / 1e6 / (TICKS / 60.0 * PLAYERS);
            r.server_ms += (double)(purr_time_now_ns() - between) / 1e6 / (TICKS / 60.0);
        }
        for (int i = 0; i < PLAYERS; i++) {
            const purr_client_status status = purr_client_status_of(m[i].client);
            if (tick > SETTLE && c->boost_every && (tick + i * 17) % c->boost_every == 0) m[i].local.Asked.boost = 3;
            purr_local_set_session(&m[i].local, status.state, status.player, 0, false, false, "");
            const purr_view_worlds view = purr_client_view(m[i].client);
            purr_local_events(&m[i].local, &m[i].log);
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
    const double seconds = TICKS / 60.0, each = seconds * PLAYERS;
    for (int k = 0; k < KINDS; k++) {
        const double sent = (double)(server_wire.bytes[k] - before_server.bytes[k]) / each;
        r.down += sent;
        if (k == KIND_SERVER) r.down_frames = sent;
        if (k == KIND_CHUNK || k == KIND_SPARE) r.down_repairs += sent;
        for (int i = 0; i < PLAYERS; i++) r.up += (double)(m[i].wire.bytes[k] - before[i].bytes[k]) / each;
    }
    r.datagrams = (double)(server_wire.datagrams - before_server.datagrams) / each;
    r.journal = (double)(journal_bytes - was_journal) / each;
    r.records = (double)(journal_records - was_records) / each;
    r.causes = (double)(journal_causes - was_causes) / each;
    for (int i = 0; i < PLAYERS; i++) {
        const purr_client_status status = purr_client_status_of(m[i].client);
        PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
        r.repairs += (double)(status.repairs - was[i].repairs) / each;
        r.again += (double)(status.again_ticks - was[i].again_ticks) / each;
        r.resyncs += status.resyncs;
        r.resends += status.world_resends;
    }
    const purr_world *match = purr_server_world(server);
    r.bots = match->Arena.next;
    r.hits = match->Arena.hits;
    for (uint32_t i = 0; i < match->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&match->entities, i);
        r.shots += purr_entity_alive(&match->entities, e) && purr_has_Shot(match, e);
    }
    r.fired = m[0].local.Heard.fired;
    r.struck = m[0].local.Heard.struck;
    r.sure_struck = m[0].local.Heard.sureStruck;
    for (int i = 0; i < PLAYERS; i++) {
        purr_client_destroy(m[i].client);
        purr_event_log_free(&m[i].log);
        purr_local_free(&m[i].local);
    }
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    *out = r;
}

static void show(const scenario *c, const result *r)
{
    printf("%-26s down %8.0f B/s (frames %8.0f, repairs %8.0f, %4.0f datagrams) up %6.0f B/s | journal %8.0f B/s, "
           "%5.0f records, %5.0f of them deaths | repairs %5.1f/s, again %6.1f ticks/s | server %5.1f ms/s, client %5.1f | %d bots, %d shots, %d hits, heard %d %d %d\n",
           c->name, r->down, r->down_frames, r->down_repairs, r->datagrams, r->up, r->journal, r->records, r->causes,
           r->repairs, r->again, r->server_ms, r->client_ms, r->bots, r->shots, r->hits, r->fired, r->struck, r->sure_struck);
}

PURR_TEST(visibility_traffic)
{
    const scenario cases[] = {
        // (A tenth or so more than each sends as this is written: a change that costs more says so here)
        {"100 bots walk", 100, 0, 0, 0, 0, false, {3150, 3300, 5500}},
        {"100 bots walk, commands", 100, 0, 0, 120, 0, false, {3250, 3400, 5700}},
        {"100 bots walk, some wait", 100, 0, 10, 0, 0, false, {3150, 3300, 5500}},
        {"100 bots shoot", 100, 60, 0, 0, 0, false, {3150, 3950, 6900}},
        {"100 bots shoot, 2% lost", 100, 60, 0, 0, 0.02, false, {4300, 5400, 10300}},
        {"100 bots shoot, all told", 100, 60, 0, 0, 0, true, {3150, 3950, 19000}},
        {"400 bots walk", 400, 0, 0, 0, 0, false, {3150, 3300, 10100}},
        {"400 bots shoot", 400, 60, 0, 0, 0, false, {3150, 3950, 21500}},
        {"400 bots shoot, commands", 400, 60, 0, 120, 0, false, {3250, 4100, 21700}},
        {"400 bots, all of it", 400, 60, 10, 120, 0.02, false, {4500, 5700, 26800}},
    };
    for (uint32_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        result r;
        play(&cases[i], &r);
        show(&cases[i], &r);
        PURR_CHECK(r.bots == cases[i].bots && r.resyncs == 0);
        PURR_CHECK(r.down <= cases[i].most[VISIBILITY_TRAFFIC]);
#if VISIBILITY_TRAFFIC == 1
        // Everything shown: every player's machine makes the same match, commands and all
        PURR_CHECK(r.repairs == 0.0);
#endif
    }
}
