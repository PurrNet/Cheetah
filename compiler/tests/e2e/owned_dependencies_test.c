#include "game.h"
#include "purr_test.h"
#include <stdlib.h>

static void sample(void *user, uint32_t tick, void *input)
{
    (void)user; (void)tick;
    *(Controls *)input = (Controls){0};
}
PURR_TEST(owned_prediction_keeps_transitive_helpers_and_event_dependencies)
{
    purr_loopback *net = purr_loopback_create(42);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.04});
    const purr_server_desc sd = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    purr_server *server = purr_server_create(&sd, 0);
    const purr_client_desc cd = {.game = &purr_game_api, .sample = sample, .lead = 2,
        .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1)};
    purr_client *client = purr_client_create(&cd, 0);
    int checked = 0;
    for (int frame = 1; frame <= 720; frame++) {
        const double now = frame / 60.0;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
        const purr_client_status s = purr_client_status_of(client);
        if (frame < 120 || s.predicted_tick <= s.verified_tick) continue;
        const purr_world *p = purr_client_world(client), *v = purr_client_verified_world(client);
        const int lead = (int)(s.predicted_tick - s.verified_tick);
        PURR_CHECK(p->Source.value == v->Source.value + lead);
        PURR_CHECK(p->Middle.value == p->Source.value * 2);
        PURR_CHECK(p->EventValue.value == p->Middle.value);
        PURR_CHECK(p->QueryValue.calls == v->QueryValue.calls + lead);
        PURR_CHECK(p->WorldValue.calls == v->WorldValue.calls + lead);
        PURR_CHECK(p->SpawnPrerequisite.value == v->SpawnPrerequisite.value + lead);
        if (s.predicted_tick > 120) PURR_CHECK(p->SpawnEffect.value == 121);
        if (s.predicted_tick > 153) PURR_CHECK(p->TaskValue.done == 1);
        PURR_CHECK(p->arch1_Owner_Controlled.count == 1);
        if (frame > 200) {
            const Controlled controlled = PURR_AT(p, arch1_Owner_Controlled, Controlled, 0);
            // Events dispatch at the end of the tick; the query producer is
            // explicitly ordered before Control.
            PURR_CHECK(controlled.value == p->Middle.value + p->EventValue.value - 2
                + p->QueryValue.calls + p->TaskValue.done);
        }
        PURR_CHECK(p->Unrelated.calls <= v->Unrelated.calls);
        PURR_CHECK(v->Unrelated.calls > 0);
        checked++;
    }
    const purr_client_status s = purr_client_status_of(client);
    PURR_CHECK(checked > 100 && s.repairs == 0 && s.resyncs == 0 && s.world_resends == 0);
    PURR_CHECK(s.near_kept > 100);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

PURR_TEST(owned_prediction_without_owned_entities_keeps_globals_confirmed)
{
    purr_world world = {0}, copy = {0}, loaded = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    PURR_CHECK(purr_game_api.predict_far(&world, purr_player_from_index(0), NULL));
    purr_world_copy(&copy, &world);
    purr_world_tick(&copy);
    PURR_CHECK(copy.Source.value == 0 && copy.Unrelated.calls == 0);
    const uint32_t size = purr_world_pack(&copy, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes);
    PURR_CHECK(purr_world_pack(&copy, bytes, size) == size);
    PURR_CHECK(purr_world_unpack(&loaded, bytes, size));
    PURR_CHECK(!loaded.purr_owned_predicting);
    for (unsigned i = 0; i < sizeof loaded.purr_owned_selected / sizeof loaded.purr_owned_selected[0]; i++)
        PURR_CHECK(!loaded.purr_owned_selected[i]);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&loaded));
    purr_world_tick(&loaded); // No prediction marker: normal confirmed execution.
    PURR_CHECK(loaded.Source.value == 1 && loaded.Unrelated.calls == 1);
    free(bytes);
    purr_world_free(&loaded); purr_world_free(&copy); purr_world_free(&world);
}
