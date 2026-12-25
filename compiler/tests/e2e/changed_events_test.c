#include <string.h>

#include "game.h"
#include "purr_test.h"

// Local handlers of Changed<...>: a field of the match that changed over a
// tick, heard with what it was and what it is, on a C host that ticks a world
// itself and on machines of a match on a loopback network in made-up time.

static purr_views views;

static bool shield_at(const uint32_t tick)
{
    return tick >= 89u && tick <= 92u;
}

static purr_entity unit(const purr_world *w, const int32_t id)
{
    for (uint32_t i = 0; w && i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Unit(w, e) && purr_get_Unit(w, e).id == id) return e;
    }
    return (purr_entity){0};
}

// What every machine hears the same: units 1 and 3's health, unit 2's level and the score's points
static void check_agreed(const Heard *heard)
{
    PURR_CHECK(heard->ids == ((1 << 1) | (1 << 3)));
    PURR_CHECK(heard->sureHealth == 3 && heard->sureSum == 1009 + 100 + 908 && heard->sureWrong == 0);
    PURR_CHECK(heard->levels == 1 && heard->level == 20003);
    PURR_CHECK(heard->points == 1 && heard->pointsLast == 10);
    PURR_CHECK(heard->steady == 0);
    PURR_CHECK(heard->lit == 1 && heard->aimed == 3.0);
}

// A host with one world: each change is heard by both kinds of handler at the next frame, and the world goes the
// same with a log as without.
PURR_TEST(changed_events_plain_host)
{
    static purr_world world, quiet;
    static purr_local local;
    purr_event_log events = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_init(&quiet, 1.0f / 60.0f);
    purr_local_init(&local);
    purr_world *both[] = {&world, &quiet};
    for (int i = 0; i < 2; i++) {
        purr_world_player_joined(both[i], purr_player_from_index(0));
        purr_world_player_joined(both[i], purr_player_from_index(1));
    }
    for (uint32_t tick = 0; tick < 140u; tick++) {
        for (int i = 0; i < 2; i++) purr_world_set_input(both[i], purr_player_from_index(1), (Controls){.shield = shield_at(tick)});
        purr_world_tick_events(&world, NULL, &events);
        purr_world_tick(&quiet);
        PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&quiet));
        if (tick % 3u != 2u) continue;
        purr_local_events(&local, &events);
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        if (tick < 30u) PURR_CHECK(local.Heard.health == 0);
    }
    purr_local_events(&local, &events);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    const Heard *heard = &local.Heard;
    check_agreed(heard);
    // 10 to 9 at tick 30, 1 to 0 at 110, and 9 to 8 at 120: nothing at 40, when it went back, or at 90, shielded
    PURR_CHECK(heard->health == 3 && heard->sum == 1009 + 100 + 908 && heard->wrong == 0);
    PURR_CHECK(heard->ticks == 30 + 110 + 120); // Time as the tick that changed it
    PURR_CHECK(purr_get_Health_local(&local, unit(&world, 1)).changes == 2);
    PURR_CHECK(purr_get_Health_local(&local, unit(&world, 3)).changes == 1);
    PURR_CHECK(purr_get_Health_local(&local, unit(&world, 4)).changes == 0);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
    purr_world_free(&quiet);
}

// ---------------------------------------------------------------------------
// A match on a network

static purr_loopback *net;
static purr_server *server;
static purr_client *clients[2];
static int who[2] = {0, 1};
static double now;
static purr_local local;
static purr_event_log heard_0;

static void sample(void *user, const uint32_t tick, void *input)
{
    const int player = *(const int *)user;
    Controls *c = input;
    *c = (Controls){0};
    c->shield = player == 1 && shield_at(tick);
}

static void join(const int number, purr_event_log *events)
{
    if (events) events->taken = true;
    const purr_client_desc desc = {
        .game = &purr_game_api,
        .transport = purr_loopback_endpoint(net, (uint32_t)number + 2u),
        .server = purr_loopback_address(1),
        .sample = sample,
        .user = &who[number],
        .lead = 2,
        .events = events,
    };
    clients[number] = purr_client_create(&desc, now);
}

static void run(const double until)
{
    bool odd = false;
    while (now < until) {
        now += (odd = !odd) ? 0.011 : 0.022;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < 2; i++) purr_client_update(clients[i], now);
        purr_server_update(server, now);
        const purr_view_worlds view = purr_client_view(clients[0]);
        purr_local_events(&local, &heard_0);
        purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha, &local,
                   &views);
        PURR_CHECK(local.Heard.sureWrong == 0); // Never confirmed
    }
}

PURR_TEST(changed_events_net_heard_once_through_wrong_predictions)
{
    now = 0.0;
    net = purr_loopback_create(2026);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    server = purr_server_create(&desc, now);
    purr_local_init(&local);
    heard_0 = (purr_event_log){0};
    join(0, &heard_0);
    join(1, NULL);
    run(3.0);
    const purr_world *match = purr_server_world(server);
    PURR_REQUIRE(match->Time.tick > 140);
    PURR_CHECK(purr_client_status_of(clients[0]).again_ticks > 0);
    const Heard *heard = &local.Heard;
    check_agreed(heard);
    // The first player's machine predicted tick 90 without the shield: heard as predicted, once through every run
    // of it again, never confirmed and not taken back. Every other change heard once, as it was predicted.
    PURR_CHECK(heard->wrong == 1);
    PURR_CHECK(heard->health == 4 && heard->sum == 1009 + 100 + 908 + 907);
    PURR_CHECK(purr_get_Health(match, unit(match, 1)).value == 8);
    PURR_CHECK(purr_get_Health_local(&local, unit(match, 1)).changes == 3);
    for (int i = 0; i < 2; i++) {
        PURR_CHECK(purr_client_status_of(clients[i]).resyncs == 0 && purr_client_status_of(clients[i]).world_resends == 0);
        purr_client_destroy(clients[i]);
    }
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    purr_event_log_free(&heard_0);
    purr_local_free(&local);
}
