#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// many_components.purr: components with numbers up to 1016 are the components they say they are, in a tick, a query, a
// change, a move between layouts, a save, a delta, a view and what a client is sent, and so is every one 256 before.

#define RUNNERS 12
#define DT (1.0f / 60.0f)
#ifdef HIDDEN
#define HIDES 1
#else
#define HIDES 0
#endif

#ifdef HIDDEN // A game that hides state has their numbers in its header
#define APART(high, low) _Static_assert(PURR_COMPONENT_ID_##high == PURR_COMPONENT_ID_##low + 256u, #high " isn't 256 after " #low)
APART(Runner, Low754);
APART(Health, Low755);
APART(Carried, Low756);
APART(Marked, Low757);
APART(Tail, Low758);
#endif

static purr_world world;
static purr_world base;
static purr_world made;
static purr_local local;
static purr_views views;

static bool same(const purr_world *a, const purr_world *b)
{
    const uint32_t size = purr_world_pack(a, NULL, 0);
    if (purr_world_pack(b, NULL, 0) != size) return false;
    uint8_t *x = malloc(size), *y = malloc(size);
    purr_world_pack(a, x, size);
    purr_world_pack(b, y, size);
    const bool equal = memcmp(x, y, size) == 0;
    free(x);
    free(y);
    return equal && purr_world_hash(a) == purr_world_hash(b);
}

static void ticks(purr_world *w, const int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(w);
}

// The runner with this id, or none
static purr_entity runner(const purr_world *w, const int id)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Runner(w, e) && purr_get_Runner(w, e).id == id) return e;
    }
    return (purr_entity){0};
}

// Every runner has what the systems gave it by tick `at`, and only that; `hidden` is one the world isn't told of
static void check_runners(const purr_world *w, const int at, const int hidden)
{
    int seen = 0, carried = 0, marked = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Runner(w, e)) {
            PURR_CHECK(!purr_has_Health(w, e) && !purr_has_Carried(w, e) && !purr_has_Marked(w, e) && !purr_has_Tail(w, e));
            continue;
        }
        const Runner r = purr_get_Runner(w, e);
        PURR_CHECK(r.id != hidden);
        seen++;
        PURR_CHECK(r.ticks == at && r.position.x == (float)(r.id * at));
        PURR_CHECK(purr_has_Health(w, e) && purr_get_Health(w, e).value == 100 - r.hits);
        PURR_CHECK(r.hits >= at / 4 && r.hits <= at / 4 + 1);
        PURR_CHECK(purr_has_Tail(w, e) == (r.id % 2 == 0));
        const bool carries = r.id % 2 == 0 && at > 5 && (at <= 40 || r.id % 4 != 0);
        PURR_CHECK(purr_has_Carried(w, e) == carries && (!carries || purr_get_Carried(w, e).by == r.id));
        const bool marks = r.id % 3 == 0 && at > 6;
        PURR_CHECK(purr_has_Marked(w, e) == marks && (!marks || purr_get_Marked(w, e).stamp == r.id * 10));
        PURR_CHECK(!purr_has_Low754(w, e) && !purr_has_Low755(w, e) && !purr_has_Low756(w, e) && !purr_has_Low757(w, e) && !purr_has_Low758(w, e)
                   && !purr_has_Low1009(w, e));
        carried += carries ? 1 + r.id * 100 : 0;
        marked += marks ? 1 + r.id * 1000 : 0;
    }
    PURR_CHECK(seen == RUNNERS - (hidden >= 0));
    if (hidden >= 0) return; // What the server counted has the one this world isn't told of
    PURR_CHECK(w->Totals.runners == RUNNERS && w->Totals.carried == carried && w->Totals.marked == marked);
    PURR_CHECK(w->Totals.lows == 6 && w->Totals.low == 1754 + 1755 + 1756 + 1757 + 1758 + 2009);
}

PURR_TEST(many_components_tick)
{
    purr_world_init(&world, DT);
    ticks(&world, 50);
    check_runners(&world, 50, -1);
    // The ones who carried went on writing down where they were, in a list of their own
    const purr_entity one = runner(&world, 2), other = runner(&world, 10);
    PURR_REQUIRE(purr_list_count(purr_get_Tail(&world, one).path) == 20);
    PURR_REQUIRE(purr_list_count(purr_get_Tail(&world, other).path) == 20);
    purr_world_free(&world);
}

PURR_TEST(many_components_are_saved_and_sent_as_deltas)
{
    purr_world_init(&world, DT);
    ticks(&world, 4);
    purr_world_copy(&base, &world); // None is carried or marked yet
    ticks(&world, 6);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    purr_world_pack(&world, bytes, size);
    PURR_REQUIRE(purr_world_unpack(&made, bytes, size));
    PURR_CHECK(same(&made, &world));
    free(bytes);
    uint32_t delta_size;
    uint8_t *delta = purr_world_pack_delta(&world, &base, NULL, 0, &delta_size);
    PURR_REQUIRE(purr_world_unpack_delta(&made, &base, delta, delta_size));
    PURR_CHECK(same(&made, &world));
    free(delta);
    ticks(&world, 40);
    ticks(&made, 40);
    ticks(&base, 46);
    PURR_CHECK(same(&made, &world) && same(&base, &world));
    check_runners(&made, 50, -1);
    purr_world_free(&world);
    purr_world_free(&base);
    purr_world_free(&made);
}

#ifndef HIDDEN
// Two decks alike would deal the same: each singleton's generator starts by its own number, past 255 too
PURR_TEST(many_singletons_are_seeded_apart)
{
    purr_world_init(&world, DT);
#define DECK(n) world.Deck##n.random
#define TEN(n) DECK(n##0), DECK(n##1), DECK(n##2), DECK(n##3), DECK(n##4), DECK(n##5), DECK(n##6), DECK(n##7), DECK(n##8), DECK(n##9)
    const purr_random decks[260] = {
        DECK(0), DECK(1), DECK(2), DECK(3), DECK(4), DECK(5), DECK(6), DECK(7), DECK(8), DECK(9),
        TEN(1), TEN(2), TEN(3), TEN(4), TEN(5), TEN(6), TEN(7), TEN(8), TEN(9), TEN(10), TEN(11), TEN(12), TEN(13),
        TEN(14), TEN(15), TEN(16), TEN(17), TEN(18), TEN(19), TEN(20), TEN(21), TEN(22), TEN(23), TEN(24), TEN(25)};
    int alike = 0;
    for (int i = 0; i < 260; i++) for (int j = 0; j < i; j++) alike += memcmp(&decks[i], &decks[j], sizeof decks[i]) == 0;
    PURR_CHECK(alike == 0);
    purr_world_free(&world);
}
#endif

// A view has each runner, and a local handler hears its changes
PURR_TEST(many_components_are_shown)
{
    static purr_event_log events;
    purr_world_init(&world, DT);
    purr_local_init(&local);
    int hits = 0;
    for (int i = 0; i < 20; i++) {
        purr_world_tick_events(&world, NULL, &events);
        purr_local_events(&local, &events);
        const Panel before = local.Panel;
        purr_frame(&world, NULL, 1.0f, NULL, NULL, DT, &local, &views);
        PURR_CHECK(local.Panel.seen - before.seen == 3 * RUNNERS && local.Panel.ids - before.ids == RUNNERS * (RUNNERS - 1) / 2);
    }
    for (int id = 0; id < RUNNERS; id++) hits += purr_get_Runner(&world, runner(&world, id)).hits;
    PURR_CHECK(hits > 0 && local.Panel.hits == hits);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
}

// Each of two players has what the server does, having run ticks ahead and again; with HIDDEN one isn't sent runner 7
PURR_TEST(many_components_on_a_network)
{
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(2026);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.04, .jitter = 0.01, .loss = 0.05});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
                                                                 .transports = {purr_loopback_endpoint(net, 1)}}, now);
    purr_client *clients[2] = {0};
    for (bool odd = false; now < 3.0; odd = !odd) {
        now += odd ? 0.011 : 0.022;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < 2; i++) {
            if (!clients[i] && now > 0.3 * i) { // In the order they came
                clients[i] = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2u + (uint32_t)i),
                                                                    .server = purr_loopback_address(1), .lead = 2}, now);
            }
            if (clients[i]) purr_client_update(clients[i], now);
        }
        purr_server_update(server, now);
    }
    const purr_world *match = purr_server_world(server);
    PURR_REQUIRE(match->Time.tick > 100);
    check_runners(match, purr_get_Runner(match, runner(match, 1)).ticks, -1);
    for (int i = 0; i < 2; i++) {
        const purr_client_status status = purr_client_status_of(clients[i]);
        PURR_REQUIRE(status.state == PURR_SESSION_CONNECTED && purr_player_index(status.player) == i);
        PURR_CHECK(status.resyncs == 0 && status.world_resends == 0);
        const purr_view_worlds view = purr_client_view(clients[i]);
        PURR_REQUIRE(view.verified != NULL && view.current != NULL);
        const purr_world *worlds[2] = {view.verified, view.current};
        for (int j = 0; j < 2; j++) {
            const int at = purr_get_Runner(worlds[j], runner(worlds[j], 1)).ticks;
            PURR_CHECK(at > 80);
            check_runners(worlds[j], at, HIDES && i == 0 ? 7 : -1);
        }
        purr_client_destroy(clients[i]);
    }
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}
