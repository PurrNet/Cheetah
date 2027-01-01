#include "game.h"
#include "purr_test.h"
#include <stdio.h>

#ifdef PURR_TEST_RANGE
#define TEST_MODE PURR_PREDICTION_ROLLBACK
#else
#define TEST_MODE PURR_PREDICTION_OWNED
#endif

static void sample(void *user, uint32_t tick, void *input)
{
    (void)user; (void)tick;
    *(Controls *)input = (Controls){0};
}

static uint32_t client_ticks;
static void counted_tick(void *world, const purr_jobs *jobs)
{
    client_ticks++;
    purr_game_api.tick(world, jobs);
}

static purr_client_status compare_mode(purr_prediction mode, uint32_t *ticks)
{
    purr_game game = purr_game_api;
    game.prediction = mode;
    game.tick_events = NULL;
    game.tick = counted_tick;
    client_ticks = 0;
    purr_loopback *net = purr_loopback_create(17);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.1});
    const purr_server_desc sd = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    purr_server *server = purr_server_create(&sd, 0);
    const purr_client_desc cd = {.game = &game, .transport = purr_loopback_endpoint(net, 2),
        .server = purr_loopback_address(1), .sample = sample, .lead = 2};
    purr_client *client = purr_client_create(&cd, 0);
    for (int frame = 1; frame <= 720; frame++) {
        const double now = (double)frame / 60.0;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
    }
    const purr_client_status result = purr_client_status_of(client);
    *ticks = client_ticks;
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    return result;
}

PURR_TEST(predict_owned_and_delay_confirm_without_recurring_world_transfers)
{
    uint32_t owned_ticks, delay_ticks;
    const purr_client_status owned = compare_mode(TEST_MODE, &owned_ticks);
    const purr_client_status delay = compare_mode(PURR_PREDICTION_DELAY, &delay_ticks);
    PURR_CHECK(owned.state == PURR_SESSION_CONNECTED && delay.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(owned.repairs == 0 && delay.repairs == 0);
    PURR_CHECK(owned.resyncs == 0 && owned.world_resends == 0 && delay.resyncs == 0 && delay.world_resends == 0);
    PURR_CHECK(owned.verified_tick > 650 && delay.verified_tick > 650);
    PURR_CHECK(owned.world_bytes == delay.world_bytes);
    PURR_CHECK(delay_ticks < owned_ticks);
    printf("    owned/delay: client ticks %u/%u, world bytes %llu/%llu\n", owned_ticks, delay_ticks,
        (unsigned long long)owned.world_bytes, (unsigned long long)delay.world_bytes);
}

PURR_TEST(predict_owned_includes_children_and_excludes_nearby_and_unpositioned_others)
{
    purr_loopback *net = purr_loopback_create(17);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.1});
    const purr_server_desc sd = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    purr_server *server = purr_server_create(&sd, 0);
    const purr_client_desc cd = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2),
        .server = purr_loopback_address(1), .sample = sample, .lead = 2};
    purr_client *client = purr_client_create(&cd, 0);
    int checked = 0;
    for (int frame = 1; frame <= 720; frame++) {
        const double now = (double)frame / 60.0;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
        const purr_client_status s = purr_client_status_of(client);
        if (frame < 120 || s.predicted_tick <= s.verified_tick) continue;
        const purr_world *p = purr_client_world(client), *v = purr_client_verified_world(client);
        const int lead = (int)(s.predicted_tick - s.verified_tick);
        PURR_CHECK(p->Observed.own == v->Observed.own + lead);
        PURR_CHECK(p->Observed.child == v->Observed.child + lead);
#ifdef PURR_TEST_RANGE
        PURR_CHECK(p->Observed.other == v->Observed.other + lead);
        PURR_CHECK(p->Observed.bare == v->Observed.bare + lead);
#else
        PURR_CHECK(p->Observed.other == v->Observed.other);
        PURR_CHECK(p->Observed.bare == v->Observed.bare);
#endif
        PURR_CHECK(p->Observed.distant == v->Observed.distant);
        checked++;
    }
    PURR_CHECK(checked > 100);
    PURR_CHECK(purr_client_status_of(client).resyncs == 0 && purr_client_status_of(client).world_resends == 0);
    printf("    owned: verified %u, repairs %u, world bytes %llu\n", purr_client_status_of(client).verified_tick,
        purr_client_status_of(client).repairs, (unsigned long long)purr_client_status_of(client).world_bytes);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

// Whose heap this thread last used is nothing to it: a view asks between two updates, after any other world was gone
// through. A child is near or far by its root, which its own world's hierarchy says
PURR_TEST(predict_owned_finds_a_childs_root_whatever_world_was_used_last)
{
    static purr_world world, other;
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_init(&other, 1.0f / 60.0f);
    const purr_player_id me = purr_player_from_index(0);
    purr_game_api.player_joined(&world, me);
    purr_world_tick(&world);
    purr_world_tick(&other); // It has no player, so no child
    purr_heaps *const used = purr_world_heaps[PURR_IN_MATCH];
    PURR_CHECK(purr_game_api.predict_far(&world, me, NULL));
    PURR_CHECK(purr_world_heaps[PURR_IN_MATCH] == used); // ...and it leaves that as it was
    int children = 0;
    for (uint32_t slot = 0; slot < purr_entity_slots_used(&world.entities); slot++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, slot);
        if (purr_entity_is_null(e) || !purr_has_Body(&world, e)) continue;
        const int32_t id = purr_get_Body(&world, e).id;
        if (id == 2 || id == 3) PURR_CHECK(!purr_has_purr_far(&world, e));
        children += id == 3;
    }
    PURR_CHECK(children == 1);
    purr_world_free(&world);
    purr_world_free(&other);
}

// ...and who owns it isn't left out with the rest of a far row: given to this player, it is near from then on. Nor may
// something near be a player's whose input isn't guessed at
PURR_TEST(predict_owned_keeps_no_ticks_from_before_something_was_given)
{
    static purr_world predicted, confirmed;
    purr_world_init(&confirmed, 1.0f / 60.0f);
    const purr_player_id me = purr_player_from_index(0), other = purr_player_from_index(1);
    purr_game_api.player_joined(&confirmed, me);
    purr_game_api.player_joined(&confirmed, other);
    purr_world_tick(&confirmed);
    purr_entity mine = {0}, theirs = {0};
    for (uint32_t slot = 0; slot < purr_entity_slots_used(&confirmed.entities); slot++) {
        const purr_entity e = purr_entity_in_slot(&confirmed.entities, slot);
        if (purr_entity_is_null(e) || !purr_has_Owner(&confirmed, e)) continue;
        if (purr_player_equal(purr_get_Owner(&confirmed, e).player, me)) mine = e;
        else theirs = e;
    }
    Transform at = purr_get_Transform(&confirmed, theirs);
    at.localPosition.x = 3000.0f;
    purr_set_Transform(&confirmed, theirs, at);
    purr_player_set near = {0};
    purr_game_api.copy_world(&predicted, &confirmed);
    PURR_CHECK(purr_game_api.predict_far(&predicted, me, &near));
    PURR_CHECK(purr_has_purr_far(&predicted, theirs) && !purr_has_purr_far(&predicted, mine));
    PURR_CHECK(purr_players_has(&near, 0) && !purr_players_has(&near, 1));
    at.localPosition.x = 3001.0f;
    purr_set_Transform(&confirmed, theirs, at);
    PURR_CHECK(purr_game_api.near_same(&predicted, &confirmed, &near, me));
    purr_set_Owner(&confirmed, theirs, (Owner){me});
    PURR_CHECK(!purr_game_api.near_same(&predicted, &confirmed, &near, me));
    purr_set_Owner(&predicted, theirs, (Owner){me}); // Given in a predicted tick too, it's still tagged far there
    PURR_CHECK(!purr_game_api.near_same(&predicted, &confirmed, &near, me));
    purr_set_Owner(&predicted, theirs, (Owner){other});
    purr_set_Owner(&confirmed, theirs, (Owner){other});
    PURR_CHECK(purr_game_api.near_same(&predicted, &confirmed, &near, me));
    purr_set_Owner(&confirmed, mine, (Owner){other}); // Both of them say so
    purr_set_Owner(&predicted, mine, (Owner){other});
    PURR_CHECK(!purr_game_api.near_same(&predicted, &confirmed, &near, me));
    purr_world_free(&predicted);
    purr_world_free(&confirmed);
}
