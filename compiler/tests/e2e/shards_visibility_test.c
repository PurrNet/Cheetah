#include "game.h"
#include "purr/shard_client.h"
#include "purr/shards.h"
#include "purr_test.h"

#include <stdio.h>
#include <string.h>

// e2e/shards_visibility.purr on the engine's orchestrator: the movers the
// root's group keeps from player 1 are hidden from them on every shard that
// has them, owned or as a ghost, and shown to player 0; and once code on the
// right region opens the group, every shard shows them to both, but not
// their Secret, which is player 0's alone on whichever shard has them. Each player
// also has a client of the right region, as a player there would, whose world
// has what that shard lets them see. And what a region's code sends to the match
// is heard once by a player at each end of the world, whoever they may see.

static purr_loopback *net;
static purr_shards *shards;
static purr_client *roots[2], *rights[2];
static double now;

static void transports(void *user, const uint32_t shard, purr_transport out[2])
{
    (void)user;
    out[0] = purr_loopback_endpoint(net, 10u + shard);
}

static purr_client *client_of(const uint32_t shard, const uint32_t endpoint, const uint64_t cookie)
{
    const purr_client_desc d = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, endpoint),
                                .server = purr_loopback_address(10u + shard), .lead = 2, .cookie = cookie};
    return purr_client_create(&d, now);
}

static void step(const double seconds)
{
    const double until = now + seconds;
    while (now < until) {
        now += 1.0 / 120.0;
        purr_loopback_set_time(net, now);
        purr_shards_update(shards, now);
        for (int p = 0; p < 2; p++) {
            if (roots[p]) purr_client_update(roots[p], now);
            if (rights[p]) purr_client_update(rights[p], now);
            // Once the root gave this player a cookie, they're let into the right region with it
            const purr_client_status root = roots[p] ? purr_client_status_of(roots[p]) : (purr_client_status){0};
            if (!rights[p] && root.state == PURR_SESSION_CONNECTED && root.cookie) rights[p] = client_of(2, 200u + (uint32_t)p, root.cookie);
        }
        // Player 1 joins after player 0, so they're players 0 and 1
        if (!roots[1] && roots[0] && purr_client_status_of(roots[0]).state == PURR_SESSION_CONNECTED) roots[1] = client_of(0, 101, 0);
    }
}

// How many of the hidden movers (ids 0 to 3) the shards have, owned or as
// ghosts, and how many of those `player` may see there
static void hidden_movers(const int player, int *held, int *seen, int *owned)
{
    *held = *seen = *owned = 0;
    for (uint32_t i = 0; i < purr_shards_count(shards); i++) {
        const purr_world *w = purr_shards_world(shards, i);
        for (uint32_t index = 0; w && index < w->entities.next_unused; index++) {
            if (!w->entities.page[index >> PURR_ENTITY_PAGE_SHIFT]) {
                index |= (1u << PURR_ENTITY_PAGE_SHIFT) - 1u;
                continue;
            }
            const purr_entity e = purr_entity_in_slot(&w->entities, index);
            if (purr_entity_is_null(e) || !purr_has_Mover(w, e) || purr_get_Mover(w, e).id > 3) continue;
            (*held)++;
            if (!purr_has_purr_ghost(w, e)) (*owned)++;
            if (purr_world_visible(w, e, purr_player_from_index(player))) (*seen)++;
        }
    }
}

// The hidden movers a client's world has, and of them those with their Secret
static int in_client_with(const purr_client *c, const bool secret)
{
    const purr_world *w = c ? purr_client_verified_world(c) : NULL;
    int count = 0;
    for (uint32_t index = 0; w && index < w->entities.next_unused; index++) {
        if (!w->entities.page[index >> PURR_ENTITY_PAGE_SHIFT]) {
            index |= (1u << PURR_ENTITY_PAGE_SHIFT) - 1u;
            continue;
        }
        const purr_entity e = purr_entity_in_slot(&w->entities, index);
        if (!purr_entity_is_null(e) && purr_has_Mover(w, e) && purr_get_Mover(w, e).id <= 3 && (!secret || purr_has_Secret(w, e))) count++;
    }
    return count;
}

static int in_client(const purr_client *c)
{
    return in_client_with(c, false);
}

PURR_TEST(shards_keep_a_group_hidden_on_every_shard_and_open_it_from_a_region)
{
    const uint64_t dropped = purr_shard_dropped();
    now = 0;
    net = purr_loopback_create(7);
    const purr_shards_desc d = {.game = &purr_game_api, .tick_rate = 60, .world = {{-40.0, -10.0, 0.0}, {40.0, 10.0, 0.0}},
                                .split = {2, 1, 1}, .transports = transports};
    shards = purr_shards_create(&d, now);
    PURR_REQUIRE(shards != NULL);
    roots[0] = client_of(0, 100, 0);
    // The movers go from the root to the left region, and on toward the
    // border: hidden from player 1 wherever they are, on the shards and in
    // the right region's world as player 1's client there has it
    int held, seen, owned, most_right = 0;
    for (int i = 0; i < 300; i++) { // 2.5 seconds: x from about -14 to -4
        step(1.0 / 120.0);
        hidden_movers(1, &held, &seen, &owned);
        PURR_CHECK(seen == 0);
        PURR_CHECK(in_client(rights[1]) == 0);
        if (in_client(rights[0]) > most_right) most_right = in_client(rights[0]);
    }
    PURR_REQUIRE(rights[0] != NULL && rights[1] != NULL);
    PURR_CHECK(purr_player_index(purr_client_status_of(rights[1]).player) == 1);
    PURR_CHECK(most_right == 4); // Player 0's client of the right region had them all, as ghosts
    hidden_movers(0, &held, &seen, &owned);
    PURR_CHECK(owned == 4);
    PURR_CHECK(held > owned); // Ghosts of them too, on the right region near the border
    PURR_CHECK(seen == held); // ...all shown to player 0, as every shard knows the group
    // Until mover 0 is past x = 10, on the right, which opens the group:
    // that waits for the root's directory, then every shard shows them all
    for (int i = 0; i < 720; i++) {
        step(1.0 / 120.0);
        hidden_movers(1, &held, &seen, &owned);
        if (owned == 4 && seen == held && seen >= 4 && in_client(rights[1]) > 0) break;
    }
    hidden_movers(1, &held, &seen, &owned);
    PURR_CHECK(owned == 4);
    PURR_CHECK(seen == held && seen >= 4);
    PURR_CHECK(in_client(rights[1]) > 0); // Player 1's client of the right region sees what it has of them now
    // ...but not their Secret, though they came from other shards, which had its restriction
    PURR_CHECK(in_client_with(rights[1], true) == 0);
    PURR_CHECK(in_client_with(rights[0], true) == in_client(rights[0]) && in_client(rights[0]) > 0);
    PURR_CHECK(purr_shard_dropped() == dropped); // The group's change waited, and was made, not dropped
    for (int p = 0; p < 2; p++) {
        const purr_client_status status = purr_client_status_of(rights[p]);
        PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
        purr_client_destroy(roots[p]);
        purr_client_destroy(rights[p]);
        roots[p] = rights[p] = NULL;
    }
    purr_shards_destroy(shards);
    shards = NULL;
    purr_loopback_destroy(net);
}

typedef struct machine {
    uint32_t index;
    purr_shard_client *client;
    purr_local local;
    purr_views views;
    purr_devices devices;
    purr_event_log heard;
} machine;

static bool reach(void *user, const uint32_t shard, const uint64_t match, purr_transport *transport, purr_address *server)
{
    (void)match;
    *transport = purr_loopback_endpoint(net, 300u + 50u * ((const machine *)user)->index + shard);
    *server = purr_loopback_address(10u + shard);
    return true;
}

PURR_TEST(shards_tell_every_player_what_a_region_sends_and_show_no_one_more)
{
    static machine machines[2];
    memset(machines, 0, sizeof machines);
    now = 0;
    net = purr_loopback_create(8);
    const purr_shards_desc d = {.game = &purr_game_api, .tick_rate = 60, .world = {{-40.0, -10.0, 0.0}, {40.0, 10.0, 0.0}},
                                .split = {2, 1, 1}, .transports = transports};
    shards = purr_shards_create(&d, now);
    PURR_REQUIRE(shards != NULL);
    int seen_hidden = 0;
    for (int i = 0; i < 4 * 60; i++) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        purr_shards_update(shards, now);
        for (uint32_t p = 0; p < 2; p++) {
            machine *m = &machines[p];
            if (!m->client) {
                if (p && purr_client_status_of(purr_shard_client_home(machines[0].client)).state != PURR_SESSION_CONNECTED) continue;
                m->index = p;
                m->heard = (purr_event_log){.taken = true};
                m->client = purr_shard_client_create(&(purr_shard_client_desc){
                    .client = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 300u + 50u * p),
                               .server = purr_loopback_address(10u), .lead = 2, .events = &m->heard},
                    .reach = reach, .user = m}, now);
                purr_local_init(&m->local);
            }
            purr_shard_client_update(m->client, now);
            purr_view_worlds more[PURR_SESSION_VIEWS];
            uint32_t ids[PURR_SESSION_VIEWS];
            purr_frame_shards(more, purr_shard_client_views(m->client, more, ids, PURR_SESSION_VIEWS));
            purr_local_events(&m->local, &m->heard);
            const purr_view_worlds home = purr_client_view(purr_shard_client_home(m->client));
            purr_views_begin(&m->views, &m->devices);
            purr_frame(home.current, home.previous, home.alpha, home.verified, home.verified_previous, home.verified_alpha,
                       &m->local, &m->views);
            purr_shard_client_mark_presented(m->client);
        }
        for (uint32_t k = 0; k < purr_shards_count(shards); k++) {
            const purr_client *c = machines[1].client ? purr_shard_client_session(machines[1].client, k) : NULL;
            if (c) seen_hidden += in_client(c);
        }
    }
    const int64_t all = ((INT64_C(1) << 16) - 2) | (((INT64_C(1) << 16) - 2) << 20);
    for (uint32_t p = 0; p < 2; p++) {
        const Ears *ears = &machines[p].local.Ears;
        PURR_CHECK(purr_shard_client_moves(machines[p].client) > 0); // Each at its own end
        PURR_CHECK(ears->guessed == all && ears->sure == all && ears->again == 0);
        // What rang at the other end isn't there for either, and player 1 has no hidden mover anywhere
        PURR_CHECK(ears->seen > 0 && ears->unseen > 0);
        if (ears->guessed != all || ears->sure != all || ears->again)
            printf("player %u: guessed %llx, sure %llx, of %llx, %d again\n", p, (unsigned long long)ears->guessed,
                   (unsigned long long)ears->sure, (unsigned long long)all, ears->again);
    }
    PURR_CHECK(seen_hidden == 0);
    for (uint32_t p = 0; p < 2; p++) {
        purr_shard_client_destroy(machines[p].client);
        purr_local_free(&machines[p].local);
        purr_event_log_free(&machines[p].heard);
    }
    purr_shards_destroy(shards);
    shards = NULL;
    purr_loopback_destroy(net);
}
