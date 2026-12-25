#include <stdlib.h>
#include <string.h>

#if defined(ENDLESS) && !defined(__wasi__)
#include <signal.h>
#endif

#include "game.h"
#include "purr_test.h"

// Match handlers of Changed<...>: a field that changed over a tick, taken by
// the match as the tick ends, in rounds while their own changes go on.

static purr_views views;

#if defined(ENDLESS) && !defined(__wasi__)
// The endless build stops the program from inside a tick (purr_endless_chain), by abort(), which ends it by a
// signal on Linux and macOS that CTest counts as a crash whatever it printed: an exit code instead, as
// chain_endless_main.c does
static void aborted(const int sig)
{
    (void)sig;
    _Exit(1);
}

__attribute__((constructor)) static void stop_by_exit(void)
{
    signal(SIGABRT, aborted);
}
#endif

static purr_entity unit(const purr_world *w, const int32_t id)
{
    for (uint32_t i = 0; w && i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Unit(w, e) && purr_get_Unit(w, e).id == id) return e;
    }
    return (purr_entity){0};
}

static void check_match(const purr_world *w)
{
    const Workshop *s = &w->Workshop;
    // 0 to 4 at tick 10 and 4 to 5 at 30; nothing at 20, set to 9 and back
    PURR_CHECK(s->level == 5 && s->board == 5 && s->loads == 2);
    // Each load's serial heard in the round after it: 0 to 1, then 1 to 2
    PURR_CHECK(s->serial == 2 && s->serials == 2 && s->sum == 1 + 102);
    const purr_entity one = unit(w, 1), two = unit(w, 2);
    PURR_REQUIRE(purr_has_Unit(w, one) && purr_has_Unit(w, two));
    PURR_CHECK(purr_get_Tally(w, one).heard == 1 && !purr_get_Unit(w, one).down);
    PURR_CHECK(purr_get_Tally(w, two).heard == 2 && purr_get_Unit(w, two).down);
}

// The handlers change the match the same whether or not a log hears it, and local handlers hear the change once
PURR_TEST(changed_match_plain_host)
{
    static purr_world world, quiet;
    static purr_local local;
    purr_event_log events = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_init(&quiet, 1.0f / 60.0f);
    purr_local_init(&local);
    for (uint32_t tick = 0; tick < 60u; tick++) {
        purr_world_tick_events(&world, NULL, &events);
        purr_world_tick(&quiet);
        PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&quiet));
        if (tick == 10u) PURR_CHECK(world.Workshop.board == 4 && world.Workshop.serials == 1); // The same tick
        purr_local_events(&local, &events);
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    }
    check_match(&world);
    check_match(&quiet);
    PURR_CHECK(local.Heard.levels == 2 && local.Heard.last == 405);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
    purr_world_free(&quiet);
}

// ---------------------------------------------------------------------------
// A match on a network: a client predicting and running ticks again comes to the server's match

PURR_TEST(changed_match_net)
{
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(2026);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    purr_server *server = purr_server_create(&desc, now);
    const purr_client_desc join = {
        .game = &purr_game_api,
        .transport = purr_loopback_endpoint(net, 2u),
        .server = purr_loopback_address(1),
        .lead = 2,
    };
    purr_client *client = purr_client_create(&join, now);
    bool odd = false;
    while (now < 2.0) {
        now += (odd = !odd) ? 0.011 : 0.022;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
    }
    const purr_world *match = purr_server_world(server);
    PURR_REQUIRE(match->Time.tick > 60);
    check_match(match);
    const purr_view_worlds view = purr_client_view(client);
    PURR_REQUIRE(view.verified != NULL);
    check_match(view.verified);
    PURR_CHECK(purr_client_status_of(client).resyncs == 0 && purr_client_status_of(client).world_resends == 0);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}
