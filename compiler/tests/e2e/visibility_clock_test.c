#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// Coroutines on the machines of players that something hidden keeps putting right (visibility_clock.purr): each tick
// comes out otherwise there, for as long as the match goes on. What goes on alike on every machine is shown as the match
// has it, at every tick; and once nothing hidden happens any more, each player's machine has the match as it is, with
// the very waits the player may be told of, and needs nothing more put right.

#define PLAYERS 3
#define TICKS 4096
#define KEPT 256u

typedef struct counts {
    int32_t routine, beats, wander;
    int32_t slid[5];
} counts;

typedef struct player {
    purr_client *client;
    uint32_t dice, confirmed; // (The last tick its machine confirmed)
    bool go, still;
    counts shown[TICKS];     // In each frame...
    int32_t shown_of[TICKS]; // ...and of which tick, 0 for none
} player;

typedef struct kept {
    uint32_t tick, size;
    uint8_t *bytes;
} kept;

// The server's network, and what it sent over it
typedef struct wire {
    purr_transport inner;
    uint64_t bytes;
} wire;

static void wire_send(void *self, purr_address to, const void *data, uint32_t size)
{
    wire *w = self;
    w->bytes += size;
    w->inner.send(w->inner.self, to, data, size);
}
static uint32_t wire_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    wire *w = self;
    return w->inner.receive(w->inner.self, from, data, capacity);
}

static player players[PLAYERS];
static counts right[TICKS];
static kept states[PLAYERS][KEPT];

static void press(void *user, const uint32_t tick, void *input)
{
    player *p = user;
    (void)tick;
    p->dice = p->dice * 1664525u + 1013904223u;
    if ((p->dice >> 10) % 17u == 0) p->go = !p->go;
    *(Controls *)input = (Controls){.go = p->go && !p->still, .aim = 1 + (int32_t)(p->dice >> 20) % 5};
}

static counts counts_of(const purr_world *w)
{
    counts c = {0};
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e)) continue;
        if (purr_has_Clock(w, e)) {
            c.routine = purr_get_Clock(w, e).routine;
            c.beats = purr_get_Clock(w, e).beats;
        } else if (purr_has_Pawn(w, e)) c.slid[purr_get_Owner(w, e).player.id] = purr_get_Pawn(w, e).slid;
        else if (purr_has_Bot(w, e)) c.wander += purr_get_Bot(w, e).routine;
    }
    return c;
}

typedef struct result {
    uint32_t shown, routine, beats, wander, slid; // Frames shown, and those with each of them wrong
    uint32_t confirmed, amiss;              // Ticks the players' machines confirmed, and those with any of it wrong
    int32_t most;                           // Ticks the clock was behind at the most
    double repairs, again, down;            // A second, for one player: repairs, predicted ticks run again, bytes
} result;

static void keep_states(const purr_world *w)
{
    for (int i = 0; i < PLAYERS; i++) {
        const uint32_t tick = (uint32_t)w->Time.tick;
        kept *k = &states[i][tick % KEPT];
        if (k->tick == tick && k->bytes) continue;
        free(k->bytes);
        k->tick = tick;
        k->bytes = purr_game_api.client_state(w, purr_client_status_of(players[i].client).player, &k->size);
    }
}

static bool play(const double latency, const double jitter, const double loss, const uint64_t seed, result *out)
{
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(seed);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = latency, .jitter = jitter, .loss = loss});
    wire sent = {.inner = purr_loopback_endpoint(net, 1)};
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
        .transports = {{.self = &sent, .send = wire_send, .receive = wire_receive}}}, now);
    PURR_CHECK(server);
    memset(right, 0, sizeof right);
    for (uint32_t i = 0; i < PLAYERS; i++) {
        memset(&players[i], 0, sizeof players[i]);
        players[i].dice = (uint32_t)seed * 77u + i * 1009u;
        players[i].client = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, i + 2u),
            .server = purr_loopback_address(1), .sample = press, .user = &players[i], .lead = 2}, now);
        PURR_CHECK(players[i].client);
    }
    const int settle = 180, busy = 1200, rest = 240;
    const double each = (double)busy / 60.0 * PLAYERS;
    purr_client_status before[PLAYERS] = {0};
    uint32_t after[PLAYERS] = {0};
    uint64_t sent_before = 0;
    for (int frame = 0; frame < settle + busy + rest; frame++) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < PLAYERS; i++) purr_client_update(players[i].client, now);
        purr_server_update(server, now);
        purr_world *match = (purr_world *)(uintptr_t)purr_server_world(server);
        if (match->Time.tick < TICKS) right[match->Time.tick] = counts_of(match);
        if (frame == settle) sent_before = sent.bytes;
        if (frame == settle + busy) {
            out->down += (double)(sent.bytes - sent_before) / each;
            match->Rest.quiet = true;
            for (int i = 0; i < PLAYERS; i++) players[i].still = true;
        }
        if (frame > settle + busy + 60) keep_states(match);
        for (int i = 0; i < PLAYERS; i++) {
            player *p = &players[i];
            const purr_client_status status = purr_client_status_of(p->client);
            if (frame == settle) before[i] = status;
            if (frame == settle + busy) {
                out->repairs += (double)(status.repairs - before[i].repairs) / each;
                out->again += (double)(status.again_ticks - before[i].again_ticks) / each;
            }
            if (frame == settle + busy + 120) after[i] = status.repairs;
            const purr_world *sure = purr_client_verified_world(p->client);
            if (frame >= settle && sure && sure->Time.tick < TICKS && (uint32_t)sure->Time.tick != p->confirmed) {
                const counts has = counts_of(sure);
                p->confirmed = (uint32_t)sure->Time.tick;
                out->confirmed++;
                out->amiss += memcmp(&has, &right[p->confirmed], sizeof has) != 0;
            }
            const purr_view_worlds view = purr_client_view(p->client);
            const purr_world *w = view.current;
            if (frame < settle || !w || w->Time.tick >= TICKS) continue;
            p->shown[frame] = counts_of(w);
            p->shown_of[frame] = w->Time.tick;
        }
    }
    bool same = true;
    for (int i = 0; i < PLAYERS; i++) {
        player *p = &players[i];
        for (int f = 0; f < TICKS; f++) {
            const counts *of = &right[p->shown_of[f]], *was = &p->shown[f];
            if (!p->shown_of[f] || !of->routine) continue; // (The last ones it predicted, which the server never ran)
            out->shown++;
            out->routine += was->routine != of->routine;
            out->beats += was->beats != of->beats;
            out->wander += was->wander != of->wander;
            const uint32_t me = purr_client_status_of(p->client).player.id;
            out->slid += was->slid[me] != of->slid[me];
            const int32_t behind = of->routine - was->routine;
            if (behind > out->most) out->most = behind;
        }
        // The player's machine as it is now, against what the match had for them at that tick
        const purr_client_status status = purr_client_status_of(p->client);
        const purr_world *has = purr_client_verified_world(p->client);
        const kept *k = has ? &states[i][(uint32_t)has->Time.tick % KEPT] : NULL;
        uint32_t size = 0;
        uint8_t *bytes = has ? purr_game_api.client_state(has, status.player, &size) : NULL;
        const bool alike = bytes && k->bytes && k->tick == (uint32_t)has->Time.tick && k->size == size && !memcmp(k->bytes, bytes, size);
        free(bytes);
        // (With packets lost it can fall further behind than the ticks kept, and is sent its world)
        if (!alike || status.repairs != after[i] || status.resyncs || (status.world_resends && loss <= 0.0)) {
            printf("    %.0f ms, %.0f%% lost, seed %u: player %d's machine %s the match, %u repairs at rest, %u worlds sent again\n",
                   latency * 2000.0, loss * 100.0, (uint32_t)seed, i, alike ? "has" : "hasn't", status.repairs - after[i], status.world_resends);
            same = false;
        }
        purr_client_destroy(p->client);
    }
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    for (int i = 0; i < PLAYERS; i++) {
        for (uint32_t k = 0; k < KEPT; k++) {
            free(states[i][k].bytes);
            states[i][k] = (kept){0};
        }
    }
    return same;
}

PURR_TEST(visibility_clock_coroutines_go_on_beside_something_hidden)
{
    static const double networks[][3] = {{0, 0, 0}, {0.03, 0, 0}, {0.03, 0.01, 0.05}, {0.075, 0.02, 0}, {0.075, 0.02, 0.05}};
    for (uint32_t n = 0; n < sizeof networks / sizeof networks[0]; n++) {
        result r = {0};
        const uint32_t seeds = 4;
        for (uint32_t seed = 1; seed <= seeds; seed++) PURR_CHECK(play(networks[n][0], networks[n][1], networks[n][2], seed, &r));
        PURR_REQUIRE(r.shown > 0u);
        if (r.routine || r.beats || r.wander || r.slid || getenv("PURR_SHOW")) {
            printf("    %.0f ms, %.0f%% lost: the clock was wrong in %.2f%% of frames (%d behind at most), its beats in %.2f%%, the bots' in %.2f%%, "
                   "their own in %.2f%%; %.1f repairs, %.0f ticks again, %.0f bytes a second\n",
                   networks[n][0] * 2000.0, networks[n][2] * 100.0, 100.0 * r.routine / r.shown, r.most, 100.0 * r.beats / r.shown,
                   100.0 * r.wander / r.shown, 100.0 * r.slid / r.shown, r.repairs / seeds, r.again / seeds, r.down / seeds);
        }
        PURR_CHECK(r.routine == 0u && r.beats == 0u && r.wander == 0u);
        PURR_CHECK(r.slid == 0u || networks[n][2] > 0.0); // (With packets lost some of their input is)
        PURR_CHECK(r.confirmed > 0u && r.amiss == 0u);
    }
}
