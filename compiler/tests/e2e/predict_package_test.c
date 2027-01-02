#include "game.h"
#include "purr_test.h"

#if !DELAY
// How many ticks a ward was simulated: the one the package's filter says no to, or the other
static int32_t ticks_of(const purr_world *w, const bool left)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Wards_Ward(w, e) && purr_get_Wards_Ward(w, e).left == left) return purr_get_Wards_Ward(w, e).ticks;
    }
    return -1;
}
#endif

PURR_TEST(a_packages_filter_goes_for_every_game_that_predicts)
{
#if DELAY
    PURR_CHECK(!purr_game_api.ask_filters);
    PURR_CHECK(!purr_game_api.predict_far);
#else
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(7);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05f});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
                                                                 .transports = {purr_loopback_endpoint(net, 1)}}, now);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2),
                                                                 .server = purr_loopback_address(1), .lead = 2}, now);
    int compared = 0;
    for (int frame = 0; frame < 200; frame++) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        purr_client_update(client, now);
        const purr_client_status is = purr_client_status_of(client);
        const purr_world *sure = purr_client_verified_world(client), *shown = purr_client_world(client);
        if (frame < 100 || !sure || is.predicted_tick <= is.verified_tick) continue;
        compared++;
        PURR_CHECK(ticks_of(shown, false) - ticks_of(sure, false) == (int32_t)(is.predicted_tick - is.verified_tick));
        PURR_CHECK(ticks_of(shown, true) <= ticks_of(sure, true));
    }
    PURR_CHECK(compared > 50);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
#endif
}
