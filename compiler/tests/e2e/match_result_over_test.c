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
    static char out[4][1024];
    static int next;
    char *text = out[next++ & 3];
    const void *world = purr_session_over(s);
    const uint32_t size = world ? purr_game_api.match_result(world, (uint8_t *)text, sizeof out[0] - 1u) : 0u;
    text[size < sizeof out[0] ? size : 0u] = '\0';
    return text;
}

PURR_TEST(match_result_is_there_once_its_over_on_every_machine)
{
    static const purr_net_conditions networks[] = {
        {0}, {.latency = 0.02}, {.latency = 0.06, .jitter = 0.03, .loss = 0.1}, {.latency = 0.15, .jitter = 0.05, .loss = 0.2}};
    for (uint32_t n = 0; n < 4u; n++) {
        for (uint64_t seed = 1; seed <= 5u; seed++) {
            pair p = begin(seed, networks[n]);
            for (int i = 0; i < 1200 && !(p.over_at[0] > 0.0 && p.over_at[1] > 0.0); i++) {
                PURR_CHECK(p.over_at[0] > 0.0 || !purr_session_over(p.host)); // While it's played, there's its world
                PURR_CHECK(p.over_at[1] > 0.0 || !purr_session_over(p.joined));
                update(&p);
            }
            PURR_CHECK(p.reason[0] == PURR_DISCONNECT_ENDED);
            PURR_CHECK(!purr_session_world(p.host) && !purr_session_world(p.joined));
            const char *host = result_of(p.host), *joined = result_of(p.joined);
            PURR_CHECK(strstr(host, "\"winner\":[\"$player\",2]") && strstr(host, "\"track\":\"The last tick's, longer than text that is kept in place\""));
            PURR_CHECK(strstr(host, "\"placed\":[{\"player\":[\"$player\",1],\"name\":\"Second\"},{\"player\":[\"$player\",2],\"name\":\"Player 2\"}]"));
            if (p.over_at[1] <= 0.0 || strcmp(host, joined) != 0) printf("network %u, %u: %s\n    %s\n", n, (uint32_t)seed, host, joined);
            PURR_CHECK(p.over_at[1] > 0.0 && strcmp(host, joined) == 0);
            // It stays, and the next match has its own
            for (int i = 0; i < 30; i++) update(&p);
            PURR_CHECK(strcmp(result_of(p.host), host) == 0);
            purr_session_start(p.host, NULL, p.now);
            for (int i = 0; i < 10; i++) update(&p);
            PURR_CHECK(purr_session_world(p.host) && !purr_session_over(p.host) && purr_session_over(p.joined));
            purr_session_leave(p.host);
            PURR_CHECK(strstr(result_of(p.host), "\"winner\":null") && strstr(result_of(p.host), "\"track\":\"Harbour\""));
            end(&p);
        }
    }
}

// One whose network is gone as the match ends keeps the others for a moment, not till it would have timed out
PURR_TEST(match_result_waits_for_a_player_who_is_gone_a_second_at_most)
{
    pair p = begin(1, (purr_net_conditions){.latency = 0.02});
    double ended = 0.0;
    for (int i = 0; i < 1200 && p.over_at[0] <= 0.0; i++) {
        update(&p);
        const purr_world *w = purr_session_world(p.host);
        if (ended <= 0.0 && w && w->Race.together >= 58) purr_loopback_set_conditions(p.net, (purr_net_conditions){.loss = 1.0});
        if (ended <= 0.0 && w && purr_world_ended(w)) ended = p.now;
    }
    PURR_CHECK(ended > 0.0 && p.over_at[0] > ended && p.over_at[0] - ended < 1.1);
    PURR_CHECK(p.reason[0] == PURR_DISCONNECT_ENDED && strstr(result_of(p.host), "\"winner\":[\"$player\",2]"));
    // It never had the last tick: what it confirmed is what it has
    for (int i = 0; i < 600 && p.over_at[1] <= 0.0; i++) update(&p);
    PURR_CHECK(p.over_at[1] > 0.0 && p.reason[1] == PURR_DISCONNECT_TIMED_OUT);
    PURR_CHECK(strstr(result_of(p.joined), "\"winner\":null"));
    end(&p);
}

// Alone, there's nobody to wait for
PURR_TEST(match_result_ends_a_match_played_alone_in_its_last_tick)
{
    pair p = begin(1, (purr_net_conditions){0});
    purr_session_leave(p.joined);
    for (int i = 0; i < 10; i++) update(&p);
    purr_world *w = (purr_world *)(uintptr_t)purr_session_world(p.host);
    PURR_REQUIRE(w != NULL);
    purr_session_end(p.host); // As its owner ends it, unfinished: what it had come to
    update(&p);
    PURR_CHECK(p.reason[0] == PURR_DISCONNECT_ENDED && strstr(result_of(p.host), "\"winner\":null"));
    end(&p);
}
