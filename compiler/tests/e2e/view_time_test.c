#include <math.h>
#include <stdio.h>
#include <string.h>
#include "game.h"
#include "purr_test.h"

static int attack;
static int32_t advertised;
static purr_view_time stamped;
static uint32_t malicious_write(const void *input, uint8_t *out, uint32_t capacity)
{
    Controls value = *(const Controls *)input;
    stamped = purr_game_api.view_time(input);
    switch (value.viewTime.valid ? attack : 0) {
    case 1: value.viewTime.tick = advertised + 100; break;
    case 2: value.viewTime.alpha = -0.5f; break;
    case 3: value.viewTime.alpha = 1.5f; break;
    case 4: value.viewTime.alpha = NAN; break;
    case 5: value.viewTime.tick = -1; break;
    case 6: value.viewTime.tick = 0; value.viewTime.alpha = 1; break;
    case 7: value.viewTime.tick = advertised - 30; value.viewTime.alpha = 1; break;
    }
    return purr_game_api.write_input(&value, out, capacity);
}
static void sample(void *user, uint32_t tick, void *input)
{
    (void)user;
    Controls *value = input;
    value->fire = (int32_t)tick + 1;
    // Even trusted Sample cannot replace the engine's presented timestamp.
    value->viewTime = (ViewTime){.tick = 12345, .alpha = 0.5f, .valid = true};
}
PURR_TEST(view_time_is_stamped_and_server_rejects_untrusted_claims)
{
    purr_game client_game = purr_game_api;
    client_game.write_input = malicious_write;
    purr_loopback *net = purr_loopback_create(31);
    const purr_server_desc sd = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    purr_server *server = purr_server_create(&sd, 0);
    const purr_client_desc cd = {.game = &client_game, .transport = purr_loopback_endpoint(net, 2),
        .server = purr_loopback_address(1), .sample = sample, .lead = 2};
    purr_client *client = purr_client_create(&cd, 0);
    double now = 0;
    double previous_presented = -1;
    bool fractional = false;
    attack = 0;
    for (int mode = 0; mode < 8; mode++) {
        attack = mode;
        for (int i = 0; i < 70; i++) {
            now += 1.0 / 120.0;
            purr_loopback_set_time(net, now);
            advertised = ((const purr_world *)purr_server_world(server))->Time.tick;
            purr_client_update(client, now);
            purr_server_update(server, now);
            const purr_view_worlds view = purr_client_view(client);
            if (view.verified) {
                const int32_t latest = ((const purr_world *)purr_client_verified_world(client))->Time.tick;
                const double presented = (double)view.verified_tick - 1.0 + (double)view.verified_alpha;
                PURR_CHECK(view.verified_tick == (uint32_t)((const purr_world *)view.verified)->Time.tick);
                PURR_CHECK(view.verified_alpha >= 0 && view.verified_alpha <= 1 && presented <= latest);
                PURR_CHECK(presented >= previous_presented);
                previous_presented = presented;
                if (view.verified_previous) {
                    PURR_CHECK(((const purr_world *)view.verified_previous)->Time.tick + 1 == (int32_t)view.verified_tick);
                    fractional |= view.verified_alpha > 0 && view.verified_alpha < 1;
                }
            }
            purr_client_mark_presented(client);
        }
        const Seen *seen = &((const purr_world *)purr_server_world(server))->Seen;
        PURR_CHECK(purr_client_world(client) != NULL);
        PURR_CHECK(seen->fire > 0 && stamped.valid && stamped.tick != 12345);
        PURR_CHECK(seen->valid == (mode == 0));
        PURR_CHECK(seen->paramValid == seen->valid && seen->paramLast.tick == seen->last.tick && seen->paramLast.alpha == seen->last.alpha);
        if (mode) PURR_CHECK(seen->last.tick == 0 && seen->last.alpha == 0);
    }
    printf("    fractional %d, resyncs %u\n", fractional, purr_client_status_of(client).resyncs);
    PURR_CHECK(fractional && purr_client_status_of(client).resyncs == 0 && purr_client_status_of(client).world_resends == 0);
    // With no new confirmations the presentation clock holds, while prediction continues.
    for (int i = 0; i < 40; i++) {
        now += 1.0 / 120.0;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
    }
    const purr_view_worlds held = purr_client_view(client);
    PURR_CHECK(held.verified_alpha == 1 && held.verified_tick == (uint32_t)((const purr_world *)purr_client_verified_world(client))->Time.tick);
    PURR_CHECK(((const purr_world *)held.current)->Time.tick > (int32_t)held.verified_tick);
    purr_client_destroy(client); purr_server_destroy(server); purr_loopback_destroy(net);
}
