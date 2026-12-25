#include "game.h"
#include "purr_test.h"
#include <stdlib.h>

PURR_TEST(scene_preparation_visibility_keeps_private_inputs_and_sends_results)
{
    purr_loopback *net = purr_loopback_create(8741);
    const purr_transport host = purr_loopback_endpoint(net, 1), peer = purr_loopback_endpoint(net, 2);
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api,
        .tick_rate = 60, .transports = {host}}, 0);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
        .transport = peer, .server = purr_loopback_address(1)}, 0);
    PURR_REQUIRE(server && client);
    for (int frame = 0; frame < 600; frame++) {
        const double now = (double)frame / 120.0;
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        purr_client_update(client, now);
    }
    const purr_client_status status = purr_client_status_of(client);
    const purr_world *authoritative = purr_server_world(server);
    const purr_world *verified = purr_client_verified_world(client);
    PURR_REQUIRE(verified != NULL);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(authoritative->State.calls == 1 && verified->State.calls == 1);
    PURR_CHECK(verified->State.value == 12345);
    const purr_entity scene = authoritative->State.destination;
    PURR_CHECK(purr_has_Recipe(authoritative, scene) && !purr_has_Recipe(verified, scene));
    PURR_CHECK(purr_world_player_scene_prepared(authoritative, scene, status.player));
    PURR_CHECK(purr_world_scene_prepared(verified, scene, (purr_player_id){0}));
    PURR_CHECK(!purr_world_prepare_pending(verified));
    uint32_t size = 0;
    uint8_t *bytes = purr_game_api.client_state(authoritative, status.player, &size);
    purr_world restored = {0};
    PURR_REQUIRE(bytes && purr_game_api.load_client_state(&restored, bytes, size));
    PURR_CHECK(purr_get_Levels_Region(&restored, scene).purr_preparationOrder == 0);
    PURR_CHECK(restored.purr_preparation_order.value == 0);
    free(bytes);
    purr_world_free(&restored);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}
