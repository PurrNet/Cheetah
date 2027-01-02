#include "game.h"
#include "purr/shard_client.h"
#include "purr/shards.h"
#include "purr_test.h"

#include <stdio.h>
#include <string.h>

// e2e/shards_flood.purr: four regions, each sending the match 2,400 events a second that only local handlers hear.
// Walkers cross the borders on time all the same, nothing piles up between the regions, and what a machine isn't told of
// is of the kind there are thousands of, from regions it doesn't follow.

#define PLAYERS 3u
#define GUNS 4
#define WALKERS 12
#define HITS (300 * 40)
#define FALLS 12
#define STRIKES 30

static purr_loopback *net;
static purr_shards *shards;
static double now;

typedef struct machine {
    uint32_t index;
    purr_shard_client *client;
    purr_local local;
    purr_views views;
    purr_devices devices;
    purr_event_log heard;
} machine;

static machine machines[PLAYERS];

static void transports(void *user, const uint32_t shard, purr_transport out[2])
{
    (void)user;
    out[0] = purr_loopback_endpoint(net, 10u + shard);
}

static bool reach(void *user, const uint32_t shard, const uint64_t match, purr_transport *transport, purr_address *server)
{
    (void)match;
    *transport = purr_loopback_endpoint(net, 100u + 50u * ((const machine *)user)->index + shard);
    *server = purr_loopback_address(10u + shard);
    return true;
}

static void join(const uint32_t index)
{
    machine *m = &machines[index];
    m->index = index;
    m->heard = (purr_event_log){.taken = true};
    m->client = purr_shard_client_create(&(purr_shard_client_desc){
        .client = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 100u + 50u * index),
                   .server = purr_loopback_address(10u), .lead = 2, .events = &m->heard},
        .reach = reach,
        .user = m,
    }, now);
    purr_local_init(&m->local);
}

typedef struct totals {
    uint32_t outbox; // The most messages a shard still has to have delivered
    int here;        // Walkers some shard has
    int away[WALKERS];
    uint32_t shard[WALKERS]; // Which has each
    int struck[WALKERS];
    int hits[GUNS], fell[GUNS], strikes[GUNS];
} totals;

static totals count(void)
{
    totals t = {0};
    for (int i = 0; i < WALKERS; i++) t.away[i] = 1;
    for (uint32_t i = 0; i < purr_shards_count(shards); i++) {
        const purr_world *w = purr_shards_world(shards, i);
        if (!w) continue;
        purr_shard_status status;
        purr_shards_status(shards, i, &status);
        if (status.outbox > t.outbox) t.outbox = status.outbox;
        for (uint32_t index = 0; index < w->entities.next_unused; index++) {
            if (!w->entities.page[index >> PURR_ENTITY_PAGE_SHIFT]) {
                index |= (1u << PURR_ENTITY_PAGE_SHIFT) - 1u;
                continue;
            }
            const purr_entity e = purr_entity_in_slot(&w->entities, index);
            if (purr_entity_is_null(e) || purr_has_purr_ghost(w, e)) continue;
            if (purr_has_Walker(w, e) && purr_get_Walker(w, e).number < WALKERS) {
                const Walker walker = purr_get_Walker(w, e);
                t.here++;
                t.away[walker.number] = 0;
                t.shard[walker.number] = i;
                t.struck[walker.number] = walker.struck;
            }
            if (purr_has_Gun(w, e)) {
                const Gun gun = purr_get_Gun(w, e);
                t.hits[gun.number] = gun.hits;
                t.fell[gun.number] = gun.fell;
                t.strikes[gun.number] = gun.struck;
            }
        }
    }
    return t;
}

// The guns fire for five seconds, each update of the servers' being `ticks` of theirs, and everything has come after
static void fire(const char *test, const uint32_t ticks, const purr_net_conditions link)
{
    now = 0;
    memset(machines, 0, sizeof machines);
    net = purr_loopback_create(3);
    shards = purr_shards_create(&(purr_shards_desc){.game = &purr_game_api, .tick_rate = 60, .world = {{-40, -10, 0}, {40, 10, 0}},
                                                    .split = {GUNS, 1, 1}, .transports = transports}, now);
    PURR_REQUIRE(shards != NULL);
    purr_loopback_set_conditions(net, link);
    int away[WALKERS] = {0}, crossed = 0, longest = 0;
    uint32_t shard[WALKERS] = {0};
    uint32_t outbox = 0;
    while (now < 11.0) {
        now += ticks / 60.0;
        purr_loopback_set_time(net, now);
        purr_shards_update(shards, now);
        for (uint32_t i = 0; i < PLAYERS; i++) {
            machine *m = &machines[i];
            if (!m->client) {
                join(i);
                continue;
            }
            purr_shard_client_update(m->client, now);
            purr_local_events(&m->local, &m->heard);
            const purr_view_worlds home = purr_client_view(purr_shard_client_home(m->client));
            purr_views_begin(&m->views, &m->devices);
            purr_frame(home.current, home.previous, home.alpha, home.verified, home.verified_previous, home.verified_alpha,
                       &m->local, &m->views);
            purr_shard_client_mark_presented(m->client);
        }
        const totals t = count();
        if (t.outbox > outbox) outbox = t.outbox;
        for (int i = 0; i < WALKERS && now > 0.5; i++) {
            if (!t.away[i]) {
                crossed += shard[i] && shard[i] != t.shard[i];
                shard[i] = t.shard[i];
            }
            away[i] = t.away[i] ? away[i] + 1 : 0;
            if (away[i] > longest) longest = away[i];
        }
    }
    // One that crosses is on its way for an update, however many events there are
    PURR_CHECK(crossed > 40 && longest <= 2 && outbox <= 16u);
    if (crossed <= 40 || longest > 2 || outbox > 16u)
        printf("%s: %d crossings, the longest of %d updates, %u messages waiting\n", test, crossed, longest, outbox);
    const totals t = count();
    PURR_CHECK(t.here == WALKERS);
    for (int i = 0; i < WALKERS; i++) PURR_CHECK(t.struck[i] == GUNS * STRIKES);
    for (int g = 0; g < GUNS; g++) PURR_CHECK(t.hits[g] == HITS && t.fell[g] == FALLS && t.strikes[g] == STRIKES);
    for (uint32_t i = 0; i < PLAYERS; i++) {
        const machine *m = &machines[i];
        const Ears *ears = &m->local.Ears;
        const uint32_t home = purr_shard_client_home_shard(m->client);
        PURR_CHECK(ears->again == 0);
        for (int g = 0; g < GUNS; g++) {
            // What there's little of is never lost among the rest, and the match's own is heard by everyone
            PURR_CHECK(ears->fell.at[g] == (1 << FALLS) - 1 && ears->struck.at[g] == (1 << STRIKES) - 1);
            const bool near = (uint32_t)g == home - 1u;
            PURR_CHECK(near ? ears->heard.at[g] == HITS : ears->heard.at[g] > HITS / 10 && ears->heard.at[g] < HITS);
            if (near ? ears->heard.at[g] != HITS : ears->heard.at[g] <= HITS / 10 || ears->heard.at[g] >= HITS)
                printf("%s: machine %u, at home on shard %u: %d of gun %d's hits\n", test, i, home, ears->heard.at[g], g);
        }
        for (uint32_t k = 0; k < purr_shards_count(shards); k++) {
            const purr_client *c = purr_shard_client_session(m->client, k);
            PURR_CHECK(!c || purr_client_status_of(c).resyncs == 0);
        }
    }
    for (uint32_t i = 0; i < PLAYERS; i++) {
        purr_shard_client_destroy(machines[i].client);
        purr_local_free(&machines[i].local);
        purr_event_log_free(&machines[i].heard);
    }
    purr_shards_destroy(shards);
    purr_loopback_destroy(net);
}

PURR_TEST(shards_cross_on_time_under_a_flood_of_events)
{
    fire("calm", 1u, (purr_net_conditions){0});
}

// Servers that run several ticks at once, and players whose packets are lost
PURR_TEST(shards_cross_on_time_under_a_flood_on_a_bad_link)
{
    fire("bad link", 3u, (purr_net_conditions){.latency = 0.05, .jitter = 0.01, .loss = 0.02});
}
