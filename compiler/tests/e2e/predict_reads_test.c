#include "game.h"
#include "purr/debug.h"
#include "purr_test.h"

#include <stdio.h>
#include <string.h>

// Two players on one server: every thing is predicted on the first player's machine, whatever its filter reads to say so,
// and on the second's none is.

enum { THINGS = 14 };

int32_t TwiceInC(const int32_t n) { return 2 * n; }

static void still(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    *(Controls *)input = (Controls){0};
}

static uint32_t logged[2]; // What the filters said in tick 300, for the first player and for the second

static void heard(const int kind, const char *text, const char *file, const int line)
{
    char says[2][64];
    (void)file, (void)line;
    for (int k = 0; k < 2; k++) {
        snprintf(says[k], sizeof says[k], "a filter asked for PlayerID(%d) in tick 300", k);
        logged[k] += kind == PURR_DEBUG_LOG && !strcmp(text, says[k]);
    }
}

// How many ticks each thing was simulated, by its id: -1 for one that isn't there
static void count(const purr_world *w, int32_t ticks[THINGS])
{
    for (int i = 0; i < THINGS; i++) ticks[i] = -1;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Ran(w, e)) ticks[purr_get_Ran(w, e).id] = purr_get_Ran(w, e).ticks;
    }
}

PURR_TEST(a_filter_reads_all_of_the_match)
{
    double now = 0.0;
    purr_debug_log_to(heard);
    purr_loopback *net = purr_loopback_create(41);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05f});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    purr_server *server = purr_server_create(&desc, now);
    purr_client *clients[2] = {0};
    int compared = 0;
    bool wrong[2][THINGS] = {{false}};
    for (uint32_t frame = 0; frame < 400u; frame++) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        for (uint32_t k = 0; k < 2u; k++) {
            if (!clients[k] && frame == k * 60u) { // One after the other, so that the first is the first player
                const purr_client_desc cd = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2u + k),
                                             .server = purr_loopback_address(1), .sample = still, .lead = 2};
                clients[k] = purr_client_create(&cd, now);
            }
            if (!clients[k]) continue;
            purr_client_update(clients[k], now);
            const purr_client_status is = purr_client_status_of(clients[k]);
            const purr_world *sure = purr_client_verified_world(clients[k]), *shown = purr_client_world(clients[k]);
            if (frame < 240u || is.state != PURR_SESSION_CONNECTED || !sure || is.predicted_tick <= is.verified_tick) continue;
            int32_t known[THINGS], ran[THINGS];
            count(sure, known);
            count(shown, ran);
            compared++;
            for (int id = 0; id < THINGS; id++) {
                const bool predicted = ran[id] - known[id] == (int32_t)(is.predicted_tick - is.verified_tick);
                const bool left = ran[id] <= known[id] && ran[id] + 20 > known[id]; // (Kept predicted ticks run again every 0.25 s)
                PURR_CHECK(known[id] > 0);
                if (k ? left : predicted) continue;
                if (!wrong[k][id]) printf("player %u, thing %d, tick %u: ran %d ticks, %d as confirmed in %u\n", k, id, is.predicted_tick, ran[id], known[id], is.verified_tick);
                wrong[k][id] = true;
            }
        }
    }
    PURR_CHECK(compared > 200);
    PURR_CHECK(logged[0] == 1u); // Each machine asks for its own player, once a tick
    PURR_CHECK(logged[1] == 1u);
    purr_debug_log_to(NULL);
    for (uint32_t k = 0; k < 2u; k++) {
        for (int id = 0; id < THINGS; id++) PURR_CHECK(!wrong[k][id]);
        PURR_CHECK(purr_client_status_of(clients[k]).resyncs == 0u && purr_client_status_of(clients[k]).world_resends == 0u);
        purr_client_destroy(clients[k]);
    }
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}
