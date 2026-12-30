#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

typedef struct pair {
    purr_loopback *net;
    purr_session *host, *joined;
    double now;
    double over_at[2]; // When each heard that it ended, or 0
    purr_disconnect_reason reason[2];
} pair;

static void update(pair *p)
{
    p->now += 1.0 / 60.0;
    purr_loopback_set_time(p->net, p->now);
    purr_session *both[2] = {p->host, p->joined};
    for (int i = 0; i < 2; i++) {
        if (!both[i]) continue;
        purr_session_update(both[i], p->now);
        purr_session_event e;
        while (purr_session_next_event(both[i], &e)) {
            if (e.kind != PURR_SESSION_DISCONNECTED_EVENT) continue;
            p->over_at[i] = p->now;
            p->reason[i] = e.reason;
        }
    }
}

static pair begin(const uint64_t seed, const purr_net_conditions conditions)
{
    pair p = {.net = purr_loopback_create(seed)};
    const purr_session_desc desc = {.game = &purr_game_api, .tick_rate = 60};
    p.host = purr_session_create(&desc);
    p.joined = purr_session_create(&desc);
    purr_loopback_set_conditions(p.net, conditions);
    PURR_CHECK(!purr_session_over(p.host) && !purr_session_over(NULL));
    purr_session_start(p.host, NULL, p.now);
    PURR_CHECK(purr_session_open(p.host, purr_loopback_endpoint(p.net, 1)));
    purr_session_join(p.joined, purr_loopback_endpoint(p.net, 2), purr_loopback_address(1), p.now);
    return p;
}

static void end(pair *p)
{
    purr_session_destroy(p->joined);
    purr_session_destroy(p->host);
    purr_loopback_destroy(p->net);
}

static const char *result_of(const purr_session *s)
{
    static char out[2][256];
    static int next;
    char *text = out[next++ & 1];
    const void *world = purr_session_over(s);
    const uint32_t size = world ? purr_game_api.match_result(world, (uint8_t *)text, sizeof out[0] - 1u) : 0u;
    text[size < sizeof out[0] ? size : 0u] = '\0';
    return text;
}

PURR_TEST(match_result_hidden_things_end_the_match_for_every_player)
{
    static const double latencies[] = {0.0, 0.015, 0.03, 0.06, 0.1};
    for (uint32_t n = 0; n < 5u; n++) {
        int whole = 0;
        double longest = 0.0;
        for (uint64_t seed = 1; seed <= 10u; seed++) {
            pair p = begin(seed, (purr_net_conditions){.latency = latencies[n], .jitter = latencies[n] / 4.0});
            double ended = 0.0;
            for (int i = 0; i < 1200 && !(p.over_at[0] > 0.0 && p.over_at[1] > 0.0); i++) {
                update(&p);
                const purr_world *w = purr_session_world(p.host);
                if (ended <= 0.0 && w && purr_world_ended(w)) ended = p.now;
            }
            PURR_CHECK(p.reason[0] == PURR_DISCONNECT_ENDED && p.reason[1] == PURR_DISCONNECT_ENDED);
            const char *host = result_of(p.host), *joined = result_of(p.joined);
            PURR_CHECK(strcmp(host, "{\"winner\":1,\"sparks\":240}") == 0);
            whole += strcmp(host, joined) == 0;
            if (ended > 0.0 && p.over_at[0] - ended > longest) longest = p.over_at[0] - ended;
            end(&p);
        }
        printf("    %g ms: %d of 10 have the last tick, the host waited %.2f s at most\n", latencies[n] * 1000.0, whole, longest);
        PURR_CHECK(whole == 10 && longest < 0.9);
    }
}
