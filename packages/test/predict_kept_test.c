#include "predict_kept.h"
#include "purr_test.h"

// predict_kept.purr with each physics package: nearly every confirmed tick
// keeps the predicted ones after it, though a ball far away rolls on in it.

#if PREDICT_KEPT_3D
#define TEST(name) PURR_TEST(box3d_##name)
#else
#define TEST(name) PURR_TEST(box2d_##name)
int32_t b2t_restores(void);
#endif

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    *(Controls *)input = (Controls){0};
}

TEST(predicted_ticks_are_kept_while_far_bodies_move)
{
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(5);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05});
    purr_server *server = purr_server_create(
        &(purr_server_desc){.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}}, now);
    purr_client *clients[2];
    for (uint32_t i = 0; i < 2; i++) {
        clients[i] = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2u + i),
            .server = purr_loopback_address(1), .sample = sample, .lead = 2}, now);
    }
    purr_client_status from = {0};
#if !PREDICT_KEPT_3D
    int32_t restores = 0;
#endif
    for (int f = 0; f < 480; f++) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        for (int i = 0; i < 2; i++) purr_client_update(clients[i], now);
        if (f != 240) continue;
        from = purr_client_status_of(clients[0]);
#if !PREDICT_KEPT_3D
        restores = b2t_restores();
#endif
    }
    const purr_client_status to = purr_client_status_of(clients[0]);
    const uint32_t ticks = to.verified_tick - from.verified_tick;
    PURR_CHECK(to.state == PURR_SESSION_CONNECTED && to.resyncs == 0 && to.world_resends == 0);
    PURR_CHECK(ticks > 200);
    PURR_CHECK((to.near_kept - from.near_kept) * 10u > ticks * 8u);
#if !PREDICT_KEPT_3D
    // The server and both clients each find the world of their last tick: few are made from an image
    PURR_CHECK((uint32_t)(b2t_restores() - restores) * 2u < ticks);
#endif
    for (int i = 0; i < 2; i++) purr_client_destroy(clients[i]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}
