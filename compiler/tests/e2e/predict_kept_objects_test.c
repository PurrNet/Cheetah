// What an object holds is compared too (purr_game.near_same), not only which one a component keeps.

#include "game.h"
#include "purr_test.h"

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    *(Controls *)input = (Controls){0};
}

// What the near walker's bag has
static int32_t coins(const purr_world *w)
{
    if (!w || !w->arch0_Body_Walker.count) return -1;
    const uint32_t i = PURR_AT(w, arch0_Body_Walker, Walker, 0).bag.id - 1u;
    return ((const int32_t *)(const void *)w->purr_stores[0].rcols[0][i >> PURR_STORE_SHIFT])[i & PURR_STORE_MASK];
}

PURR_TEST(predict_kept_compares_what_objects_hold)
{
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(29);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.1});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    purr_server *server = purr_server_create(&desc, now);
    const purr_client_desc cd = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2),
                                 .server = purr_loopback_address(1), .sample = sample, .lead = 2};
    purr_client *client = purr_client_create(&cd, now);
    int frames = 0, behind = 0;
    while (now < 6.0) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
        const purr_client_status status = purr_client_status_of(client);
        if (status.state != PURR_SESSION_CONNECTED || status.predicted_tick <= status.verified_tick) continue;
        frames++;
        behind += coins(purr_client_world(client)) != coins(purr_client_verified_world(client));
    }
    PURR_CHECK(frames > 200);
    PURR_CHECK(behind == 0); // The far one alone adds to it, which no predicted tick does
    PURR_CHECK(purr_client_status_of(client).near_kept > 100);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}
