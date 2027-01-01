#include "game.h"
#include "purr_test.h"

#include <stdio.h>

// Two players on one server: each client's predicted world is held against the match tick by tick. A thing it predicts ran
// in every tick of it, and one it doesn't is as a confirmed tick left it.

#define TICKS 512u
#define THINGS 24

#define TABLES(X) X(arch0_Body_Ran_Enemy) X(arch1_Ran_Enemy_Marked) X(arch2_Ran) X(arch3_Ran_Turret) X(arch4_Ran_Enemy) \
    X(arch5_Ran_Rocket) X(arch6_Ran_Dead_Rocket) X(arch7_Ran_Banner) X(arch8_Ran_Enemy_Dead) X(arch9_Body_Ran) \
    X(arch10_Owner_Body_Ran) X(arch11_Owner_Body_Ran_Turret)

static void still(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    *(Controls *)input = (Controls){0};
}

// How many ticks each thing was simulated, by its id: -1 for one that isn't there
static void count(const purr_world *w, int32_t ticks[THINGS])
{
    for (int i = 0; i < THINGS; i++) ticks[i] = -1;
#define COUNT(table) \
    for (uint32_t row = 0; row < w->table.count; row++) { \
        if (PURR_ROW_GONE(w, table, row)) continue; \
        const Ran ran = PURR_AT(w, table, Ran, row); \
        PURR_CHECK(ran.id > 0 && ran.id < THINGS); \
        ticks[ran.id] = ran.ticks; \
    }
    TABLES(COUNT)
#undef COUNT
}

// Which of the two players' machines predict each thing, by the filters, and by the settings for what none of them matches
enum { NONE = 0, FIRST = 1, SECOND = 2, BOTH = 3 };

#if defined OWNED
enum { PLACELESS = NONE, NEAR = NONE, FAR = NONE, FIRSTS = FIRST, SECONDS = SECOND };
#elif defined RANGE
enum { PLACELESS = BOTH, NEAR = BOTH, FAR = NONE, FIRSTS = BOTH, SECONDS = BOTH };
#else
enum { PLACELESS = BOTH, NEAR = BOTH, FAR = BOTH, FIRSTS = BOTH, SECONDS = BOTH };
#endif

static const int expected[THINGS] = {
    [1] = FIRST, [2] = SECOND, [3] = BOTH, [4] = BOTH, [5] = SECOND,
    [6] = FIRST, [7] = FIRST, [8] = SECOND, [9] = NONE, [10] = FIRST, // What's under another thing
    [11] = FIRST, [12] = SECOND, [13] = PLACELESS, [14] = BOTH, [15] = SECOND, [16] = SECOND,
    [17] = PLACELESS, [18] = NEAR, [19] = FAR,
    [20] = FIRSTS, [21] = NONE, [22] = SECONDS, [23] = NONE, // The players' own
};

PURR_TEST(a_filter_says_what_a_client_predicts)
{
    static int32_t match[TICKS][THINGS];
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(41);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05f});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    purr_server *server = purr_server_create(&desc, now);
    purr_client *clients[2] = {0};
    static struct { uint32_t tick, sure; int32_t ticks[THINGS]; } seen[2][TICKS];
    uint32_t seen_count[2] = {0};
    for (uint32_t frame = 0; frame < 420u; frame++) {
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
            const purr_world *sure = purr_client_verified_world(clients[k]);
            if (is.state != PURR_SESSION_CONNECTED || !sure) continue;
            if (is.verified_tick < TICKS) count(sure, match[is.verified_tick]);
            if (frame < 240u || is.predicted_tick <= is.verified_tick) continue;
            seen[k][seen_count[k]].tick = is.predicted_tick;
            seen[k][seen_count[k]].sure = is.verified_tick;
            count(purr_client_world(clients[k]), seen[k][seen_count[k]].ticks);
            seen_count[k]++;
        }
    }
    for (uint32_t k = 0; k < 2u; k++) {
        const uint32_t last = purr_client_status_of(clients[k]).verified_tick;
        uint32_t compared = 0;
        for (uint32_t i = 0; i < seen_count[k]; i++) {
            if (seen[k][i].tick > last || seen[k][i].tick >= TICKS) continue;
            compared++;
            for (int id = 1; id < THINGS; id++) {
                const int32_t ran = seen[k][i].ticks[id], all = match[seen[k][i].tick][id], sure = match[seen[k][i].sure][id];
                PURR_CHECK(all > 0 && ran > 0);
                const bool predicted = ran == all, left = ran <= sure && ran + 20 > sure; // (Kept predicted ticks run again every 0.25 s)
                if ((expected[id] >> k & 1) ? !predicted : !left) {
                    printf("player %u, thing %d, tick %u (confirmed %u): ran %d ticks, %d in the match, %d as confirmed\n", k, id, seen[k][i].tick,
                           seen[k][i].sure, ran, all, sure);
                    PURR_CHECK(false);
                    i = seen_count[k];
                    break;
                }
            }
        }
        PURR_CHECK(compared > 100u);
        PURR_CHECK(purr_client_status_of(clients[k]).resyncs == 0u && purr_client_status_of(clients[k]).world_resends == 0u);
    }
    for (uint32_t k = 0; k < 2u; k++) purr_client_destroy(clients[k]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}
