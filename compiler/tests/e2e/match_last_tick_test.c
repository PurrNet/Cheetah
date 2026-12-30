#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/hosting.h"
// (The server a managed service runs in a sandbox, as a native program: managed_store_test.c)
#define PURR_MANAGED_TEST 1
#include "purr/managed_run.h"
#include "purr_test.h"

// What a match came to where something hidden ends it (match_last_tick.purr). The players' machines can't know the
// end is coming: they've the last tick from a repair, and have to be given it before the match is let go of.

#define GUESTS 2

typedef struct night {
    purr_loopback *net;
    purr_session *host;  // The machine a player hosts on...
    purr_server *server; // ...or a server nobody plays on...
    purr_hosting *hosting; // ...or one that hosts many matches, which lets go of each as it's over
    purr_hosting_client *admissions[GUESTS];
    bool managed; // ...or one a managed service runs, which stops it as it says that it's over
    purr_session *guests[GUESTS];
    double now;
    double over_at[GUESTS + 1]; // When each heard that it ended (the host last), or 0
    purr_disconnect_reason reason[GUESTS + 1];
} night;

typedef struct plan {
    const char *what;
    int every, glare;
    bool bell; // Everyone knows when it ends
} plan;

typedef enum runs { A_HOST, A_SERVER, A_HOSTING, A_MANAGED, RUNS } runs;
static const char *const runs_name[] = {"a host", "a server", "a server of many matches", "a managed server"};

static uint64_t entropy(void)
{
    static uint64_t next = 1000;
    return ++next;
}

// The service's network, which knows each player by their number on it
static purr_transport service;
void purr_managed_send(const uint32_t peer, const void *data, const uint32_t size)
{
    service.send(service.self, purr_loopback_address(peer), data, size);
}
uint64_t purr_managed_entropy(void) { return entropy(); }

static void stop_managed(void)
{
    purr_server_destroy(purr_managed_server);
    purr_managed_server = NULL;
    purr_managed_ended = false;
    purr_managed_first = purr_managed_count = 0;
}

static void update_managed(const double now)
{
    if (!purr_managed_server) return;
    uint8_t data[PURR_NET_MTU];
    purr_address from;
    for (uint32_t size; (size = service.receive(service.self, &from, data, sizeof data)) != 0;) {
        for (uint32_t i = 2; i < 2u + GUESTS; i++) {
            if (purr_address_equal(from, purr_loopback_address(i))) purr_managed_receive(i, data, size, now);
        }
    }
    purr_managed_update(now);
    if (purr_managed_status() & 0x40000000u) stop_managed();
}

static const purr_world *match_of(const night *n)
{
    if (n->managed) return purr_managed_server ? purr_server_world(purr_managed_server) : NULL;
    if (n->hosting) return purr_hosting_world(n->hosting, purr_hosting_client_match(n->admissions[0]));
    return n->server ? purr_server_world(n->server) : purr_session_server_world(n->host);
}

static void update(night *n)
{
    n->now += 1.0 / 60.0;
    purr_loopback_set_time(n->net, n->now);
    if (n->server) purr_server_update(n->server, n->now);
    for (int i = 0; n->hosting && i < GUESTS; i++) purr_hosting_client_update(n->admissions[i], n->now);
    if (n->hosting) purr_hosting_update(n->hosting, n->now);
    if (n->managed) update_managed(n->now);
    for (int i = 0; i <= GUESTS; i++) {
        purr_session *s = i < GUESTS ? n->guests[i] : n->host;
        if (!s) continue;
        purr_session_update(s, n->now);
        purr_session_event e;
        while (purr_session_next_event(s, &e)) {
            if (e.kind != PURR_SESSION_DISCONNECTED_EVENT) continue;
            n->over_at[i] = n->now;
            n->reason[i] = e.reason;
        }
    }
}

static night begin(const uint64_t seed, const purr_net_conditions conditions, const runs by)
{
    night n = {.net = purr_loopback_create(seed)};
    const purr_session_desc desc = {.game = &purr_game_api, .tick_rate = 60};
    purr_loopback_set_conditions(n.net, conditions);
    if (by == A_HOSTING) {
        n.hosting = purr_hosting_create(&(purr_hosting_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(n.net, 1),
            .max_matches = 2, .max_connections = 4, .tick_rate = 60, .idle_seconds = 10, .one_match = true, .entropy = entropy,
            .allow_anonymous_create = true, .allow_anonymous_join = true}, n.now);
    } else if (by == A_MANAGED) {
        n.managed = true;
        service = purr_loopback_endpoint(n.net, 1);
        PURR_CHECK(purr_managed_init(n.now, 1, NULL, 0, NULL, 0));
    } else if (by == A_SERVER) {
        n.server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
            .transports = {purr_loopback_endpoint(n.net, 1)}}, n.now);
    } else {
        n.host = purr_session_create(&desc);
        purr_session_start(n.host, NULL, n.now);
        PURR_CHECK(purr_session_open(n.host, purr_loopback_endpoint(n.net, 1)));
    }
    for (uint32_t i = 0; i < GUESTS; i++) {
        n.guests[i] = purr_session_create(&desc);
        if (by == A_HOSTING) {
            purr_hosting_client_desc d = {.transport = purr_loopback_endpoint(n.net, 2u + i), .server = purr_loopback_address(1),
                                          .nonce = 100u + i};
            memcpy(d.simulation, purr_game_api.simulation, sizeof d.simulation);
            n.admissions[i] = purr_hosting_client_create(&d, n.now);
        } else purr_session_join(n.guests[i], purr_loopback_endpoint(n.net, 2u + i), purr_loopback_address(1), n.now);
    }
    for (int k = 0; k < 120 && by == A_HOSTING; k++) update(&n); // Both are let in
    for (uint32_t i = 0; i < GUESTS && by == A_HOSTING; i++) {
        PURR_CHECK(purr_hosting_client_result(n.admissions[i]) == PURR_HOSTING_ACCEPTED);
        purr_session_join(n.guests[i], purr_hosting_client_transport(n.admissions[i]), purr_hosting_client_address(n.admissions[i]), n.now);
    }
    return n;
}

static void end(night *n)
{
    for (int i = 0; i < GUESTS; i++) purr_session_destroy(n->guests[i]);
    purr_session_destroy(n->host);
    purr_server_destroy(n->server);
    for (int i = 0; i < GUESTS; i++) purr_hosting_client_destroy(n->admissions[i]);
    purr_hosting_destroy(n->hosting);
    if (n->managed) stop_managed();
    purr_loopback_destroy(n->net);
}

static bool set_bomb(purr_world *w, const Bomb bomb)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Bomb(w, e)) return purr_set_Bomb(w, e, bomb);
    }
    return false;
}

// Whether every guest has the match's result, once it's over. `silent`: nothing that's sent after its last tick comes through
static bool plays(const plan *p, const uint64_t seed, const purr_net_conditions conditions, const runs by, const bool silent, double *waited)
{
    night n = begin(seed, conditions, by);
    for (int i = 0; i < 240; i++) update(&n);
    for (int i = 0; i < GUESTS; i++) PURR_CHECK(n.over_at[i] <= 0.0);
    purr_world *w = (purr_world *)(uintptr_t)match_of(&n);
    const int32_t last = w->Time.tick + 90 + (int32_t)(seed * 7u % 23u);
    PURR_CHECK(set_bomb(w, (Bomb){.end = p->bell ? 0 : last, .every = p->every, .glare = p->glare ? w->Time.tick + 1 : 0}));
    if (p->bell) w->Night.bell = last;
    double ended = 0.0;
    for (int i = 0; i < 900 && !(n.over_at[0] > 0.0 && n.over_at[1] > 0.0); i++) {
        update(&n);
        const purr_world *now = match_of(&n);
        if (ended <= 0.0 && (!now || purr_world_ended(now))) {
            ended = n.now;
            if (silent) purr_loopback_set_conditions(n.net, (purr_net_conditions){.latency = conditions.latency, .loss = 1.0});
        }
    }
    PURR_CHECK(ended > 0.0);
    bool all = true;
    for (int i = 0; i < GUESTS; i++) {
        PURR_CHECK(n.over_at[i] > 0.0 && n.reason[i] == PURR_DISCONNECT_ENDED);
        const purr_world *over = purr_session_over(n.guests[i]);
        char text[512] = {0};
        const uint32_t size = over ? purr_game_api.match_result(over, (uint8_t *)text, sizeof text - 1u) : 0u;
        text[size < sizeof text ? size : 0u] = '\0';
        const bool has = strstr(text, "\"winner\":[\"$player\",2]") && strstr(text, p->bell ? "\"score\":8" : "\"score\":7")
            && strstr(text, "The last tick's, longer than text that is kept in place") && over->Time.tick == last + 1;
        if (!has) all = false;
        if (n.over_at[i] - ended > *waited) *waited = n.over_at[i] - ended;
    }
    end(&n);
    return all;
}

static void every_guest_has_it(const plan *plans, const uint32_t count, const uint64_t seeds, const double most)
{
    static const purr_net_conditions networks[] = {{0}, {.latency = 0.015}, {.latency = 0.03}, {.latency = 0.03, .jitter = 0.01, .loss = 0.05},
        {.latency = 0.06, .jitter = 0.02}, {.latency = 0.06, .jitter = 0.02, .loss = 0.02}, {.latency = 0.1, .jitter = 0.02}};
    for (uint32_t k = 0; k < count; k++) {
        // (At 200 ms a big world takes about as long as a match that ended waits for it)
        for (uint32_t c = 0; c < (plans[k].glare ? 5u : sizeof networks / sizeof networks[0]); c += plans[k].glare ? 2u : 1u) {
            for (runs by = A_HOST; by < RUNS; by++) {
                uint32_t had = 0;
                double waited = 0.0;
                for (uint64_t seed = 1; seed <= seeds; seed++) had += plays(&plans[k], seed, networks[c], by, false, &waited);
                if (had != seeds || waited >= most || getenv("PURR_SHOW")) {
                    printf("    %s, %.0f ms, %.0f%% lost, %s: %u of %u matches gave everyone the result, %.0f ms after the end at most\n",
                           plans[k].what, networks[c].latency * 2000.0, networks[c].loss * 100.0, runs_name[by], had,
                           (uint32_t)seeds, waited * 1000.0);
                }
                PURR_CHECK(had == seeds && waited < most);
            }
        }
    }
}

#ifndef CROWD
PURR_TEST(match_result_is_everyones_where_something_hidden_ends_the_match)
{
    static const plan plans[] = {
        {.what = "sparks every tick", .every = 1},
        {.what = "sparks every third tick", .every = 3},
        {.what = "sparks every eleventh tick", .every = 11},
        {.what = "nothing before the end"},
        {.what = "sparks every tick, and an end everyone knows", .every = 1, .bell = true},
        {.what = "nothing hidden shows, and an end everyone knows", .bell = true},
    };
    every_guest_has_it(plans, sizeof plans / sizeof plans[0], 4, 1.0);
}

// Every goodbye of the server's lost, as where its machine is gone at once: what they have says that it's over
PURR_TEST(match_result_is_everyones_where_no_goodbye_comes)
{
    static const plan p = {.what = "nothing hidden shows, and an end everyone knows", .bell = true};
    for (runs by = A_HOST; by < RUNS; by++) {
        double waited = 0.0;
        PURR_CHECK(plays(&p, 1, (purr_net_conditions){.latency = 0.03}, by, true, &waited));
        PURR_CHECK(waited > 1.0 && waited < 1.5);
    }
}
#else
// ...and where what it changes is most of a big world, which goes whole
PURR_TEST(match_result_is_everyones_where_a_big_world_goes_whole)
{
    static const plan plans[] = {{.what = "every lamp every tick", .glare = 1}};
    every_guest_has_it(plans, 1, 1, 0.9);
}
#endif
