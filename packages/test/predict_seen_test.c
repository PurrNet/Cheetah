// What a filter asks of a physics package (predict_seen.purr): a client predicts the eyes that see its player past a wall
// that slides, by the same ray the match goes by, and every confirmed tick is still the server's. Everything else goes by
// the settings. An eye that sees the player is predicted from that confirmed tick on, and one that doesn't is left out
// once it hasn't for a quarter of a second, and the time its predicted ticks are kept.

#include <string.h>

#include "predict_seen.h"
#include "purr_test.h"

#if PREDICT_SEEN_3D
#define TEST(name) PURR_TEST(box3d_##name)
#define CHECK_ARENA b3t_check
#else
#define TEST(name) PURR_TEST(box2d_##name)
#define CHECK_ARENA b2t_check
#endif
void CHECK_ARENA(bool on, bool whenever); // Every write the package makes is followed: a held world restores whole

enum { WAITED = 15, LEFT = 2 * WAITED + 2 }; // A no's quarter of a second in ticks, and the most a kept run adds to it

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    *(Controls *)input = (Controls){.push = tick / 50 % 2 ? 1.0f : -1.0f};
}

static purr_client *join(purr_loopback *net, const uint32_t endpoint)
{
    const purr_client_desc desc = {
        .game = &purr_game_api,
        .transport = purr_loopback_endpoint(net, endpoint),
        .server = purr_loopback_address(1),
        .sample = sample,
        .lead = 2,
    };
    return purr_client_create(&desc, 0.0);
}

static bool eye(const void *world, const int32_t id, Eye *out)
{
    const purr_world *w = world;
    for (uint32_t i = 0; w && i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e) || !purr_has_Eye(w, e) || purr_get_Eye(w, e).id != id) continue;
        *out = purr_get_Eye(w, e);
        return true;
    }
    return false;
}

TEST(filters_see_what_the_match_sees)
{
    double now = 0.0;
    bool odd = false;
    purr_loopback *net = purr_loopback_create(23);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.06, .jitter = 0.02, .loss = 0.02});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    purr_server *server = purr_server_create(&desc, now);
    purr_client *clients[2] = {join(net, 2), join(net, 3)};
    CHECK_ARENA(true, true);
    int seen = 0, missed = 0, behind = 0, ahead = 0, turns = 0;
    bool was[2][4] = {{false}};
    while (now < 20.0) {
        now += (odd = !odd) ? 0.011 : 0.022;
        purr_loopback_set_time(net, now);
        for (int c = 0; c < 2; c++) purr_client_update(clients[c], now);
        purr_server_update(server, now);
        for (int c = 0; c < 2; c++) {
            const purr_client_status status = purr_client_status_of(clients[c]);
            if (status.state != PURR_SESSION_CONNECTED || status.verified_tick < 60 || status.predicted_tick <= status.verified_tick) continue;
            const void *shown = purr_client_world(clients[c]), *known = purr_client_verified_world(clients[c]);
            for (int id = 0; id < 4; id++) {
                Eye now_shown, now_known;
                if (!eye(shown, id, &now_shown) || !eye(known, id, &now_known)) continue;
                const int waited = c ? now_known.missed.y : now_known.missed.x;
                const bool sees = waited == 0;
                turns += sees != was[c][id];
                was[c][id] = sees;
                const bool predicted = now_shown.ran - now_known.ran == (int)(status.predicted_tick - status.verified_tick);
                const bool left_out = now_shown.ran <= now_known.ran; // (Predicted ticks that are kept have it as it was)
                if (sees) seen++, behind += !predicted;
                else if (waited > LEFT) missed++, ahead += !left_out;
            }
        }
    }
    PURR_CHECK(seen > 1000 && missed > 1000 && turns > 20); // Both were there to see
    PURR_CHECK(behind == 0);
    PURR_CHECK(ahead == 0);
    for (int c = 0; c < 2; c++) {
        const purr_client_status status = purr_client_status_of(clients[c]);
        PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.resyncs == 0 && status.world_resends == 0);
        purr_client_destroy(clients[c]);
    }
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    CHECK_ARENA(false, false);
}
