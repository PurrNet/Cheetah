#include "game.h"
#include "purr/hosting.h"
#include "purr/platform.h"
#include "purr/time.h"
#include "purr_test.h"

PURR_TEST(hosting_two_matches_over_real_udp_without_a_graphics_context)
{
    purr_transport listener = {0};
    uint16_t port = (uint16_t)(30000u + purr_platform_entropy() % 20000u);
    for (int i = 0; i < 32 && !listener.send; i++, port++)
        (void)purr_platform_udp_open(port, &listener);
    // The loop increments once after a successful open.
    port--;
    PURR_REQUIRE(listener.send);
    double now = (double)purr_time_now_ns() * 1e-9;
    const purr_hosting_desc hd = {.game = &purr_game_api, .transport = listener,
        .allow_anonymous_create = true, .allow_anonymous_join = true, .entropy = purr_platform_entropy,
        .jobs = purr_platform_jobs(), .max_matches = 2};
    purr_hosting *h = purr_hosting_create(&hd, now);
    PURR_REQUIRE(h);
    purr_hosting_client *admission[2] = {0};
    purr_client *client[2] = {0};
    for (int i = 0; i < 2; i++) {
        purr_transport transport;
        PURR_REQUIRE(purr_platform_udp_open(0, &transport));
        purr_hosting_client_desc cd = {.transport = transport,
            .server = {.kind = PURR_ADDRESS_IPV4, .host = UINT32_C(0x7f000001), .port = port},
            .nonce = purr_platform_entropy()};
        memcpy(cd.simulation, purr_game_api.simulation, 32);
        admission[i] = purr_hosting_client_create(&cd, now);
        PURR_REQUIRE(admission[i]);
    }
    const double deadline = now + 4;
    bool connected = false;
    while (now < deadline && !connected) {
        now = (double)purr_time_now_ns() * 1e-9;
        for (int i = 0; i < 2; i++) {
            purr_hosting_client_update(admission[i], now);
            if (!client[i] && purr_hosting_client_result(admission[i]) == PURR_HOSTING_ACCEPTED) {
                const purr_client_desc cd = {.game = &purr_game_api,
                    .transport = purr_hosting_client_transport(admission[i]),
                    .server = purr_hosting_client_address(admission[i])};
                client[i] = purr_client_create(&cd, now);
            }
            if (client[i]) purr_client_update(client[i], now);
        }
        purr_hosting_update(h, now);
        connected = client[0] && client[1] && purr_client_status_of(client[0]).verified_tick >= 20
                    && purr_client_status_of(client[1]).verified_tick >= 20;
        purr_yield();
    }
    PURR_CHECK(connected);
    const uint64_t a = purr_hosting_client_match(admission[0]), b = purr_hosting_client_match(admission[1]);
    PURR_CHECK(a && b && a != b && purr_hosting_match_count(h) == 2);
    for (int i = 0; i < 2; i++) {
        if (client[i]) {
            PURR_CHECK(purr_client_status_of(client[i]).resyncs == 0 && purr_client_status_of(client[i]).world_resends == 0);
            purr_client_destroy(client[i]);
        }
        purr_hosting_client_destroy(admission[i]);
    }
    purr_hosting_destroy(h);
}
