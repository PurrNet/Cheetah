#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static void sample(void *user, uint32_t tick, void *input)
{
    (void)user; (void)tick;
    *(Controls *)input = (Controls){.push = 7};
}

PURR_TEST(players_ceiling_input_and_audience_reach_the_last_player)
{
    PURR_CHECK(PURR_GAME_PLAYERS == PURR_PLAYERS_MOST && PURR_PLAYERS_MOST == 65536u);
    PURR_CHECK(purr_player_index(purr_player_from_index(65535)) == 65535);
    PURR_CHECK(purr_player_index(purr_player_from_index(65536)) == -1);
    purr_player_set set = {0};
    purr_players_add(&set, 65535);
    purr_players_add(&set, 65536); // The server's separate input slot.
    PURR_CHECK(purr_players_has(&set, 65535) && purr_players_has(&set, 65536));
    purr_players_remove(&set, 65536);
    PURR_CHECK(purr_players_has(&set, 65535));
    purr_players_remove(&set, 65535);
    PURR_CHECK(!purr_players_any(&set));
    purr_world *world = calloc(1, sizeof *world);
    PURR_REQUIRE(world);
    purr_world_init(world, 1.0f);
    purr_world_set_input(world, purr_player_from_index(65535), (Controls){.push = 7});
    PURR_CHECK(world->inputs[65535].push == 7 && world->inputs[PURR_SERVER_INPUT].push == 0);
    purr_world_free(world);
    free(world);
}

PURR_TEST(players_ceiling_last_slot_connects_replays_and_recovers)
{
    purr_world *initial = calloc(1, sizeof *initial);
    uint64_t *digests = calloc(PURR_GAME_PLAYERS, sizeof *digests);
    uint8_t (*identities)[32] = calloc(PURR_GAME_PLAYERS, sizeof *identities);
    PURR_REQUIRE(initial && digests && identities);
    purr_world_init(initial, 1.0f);
    // A restored match reserves the preceding slots without creating 65,535
    // machines. Only its final slot is unused, so HELLO must assign that one.
    for (uint32_t i = 0; i + 1u < PURR_GAME_PLAYERS; i++) digests[i] = i + 1u;
    purr_loopback *net = purr_loopback_create(19);
    purr_server_desc desc = {.game = &purr_game_api, .world = initial, .digests = digests,
        .transports = {purr_loopback_endpoint(net, 1)}};
    purr_server *server = purr_server_create(&desc, 0.0);
    PURR_REQUIRE(server);
    purr_client_desc client_desc = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2),
        .server = purr_loopback_address(1), .sample = sample, .lead = 1};
    purr_client *client = purr_client_create(&client_desc, 0.0);
    PURR_REQUIRE(client);
    double now = 0.0;
    for (int i = 0; i < 240; i++) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        purr_client_update(client, now);
    }
    const purr_client_status status = purr_client_status_of(client);
    PURR_REQUIRE(status.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(status.player.id == 65536u && status.verified_tick >= 2u && status.resyncs == 0 && status.world_resends == 0);
    const purr_world *world = purr_server_world(server);
    PURR_CHECK(world->Match.joined == 1 && world->Match.last.id == 65536u);
    PURR_CHECK(world->inputs[65535].push == 7);
    PURR_CHECK((uint32_t)world->Match.audience.players2047 == UINT32_C(0x80000000));
    // Capture only the game's metadata; no ceiling-sized stack arrays.
    purr_server_recovery recovery = {.digests = digests, .identities = identities};
    purr_server_recovery_state(server, &recovery);
    PURR_CHECK(purr_players_has(&recovery.players, 65535) && digests[65535] != 0);
    purr_world_copy(initial, world);
    uint32_t packed_size = 0;
    uint8_t *packed = purr_game_api.pack_delta(initial, NULL, NULL, 0, false, &packed_size);
    purr_world *decoded = calloc(1, sizeof *decoded);
    PURR_CHECK(purr_game_api.unpack_delta(decoded, NULL, packed, packed_size));
    purr_world_free(decoded); free(decoded); free(packed);
    purr_client_destroy(client);
    purr_server_destroy(server);
    desc.players = recovery.players;
    desc.leaving = recovery.leaving;
    desc.identities = (const uint8_t (*)[32])identities;
    desc.dt = recovery.dt;
    desc.transports[0] = purr_loopback_endpoint(net, 3);
    server = purr_server_create(&desc, now);
    PURR_REQUIRE(server);
    client_desc.transport = purr_loopback_endpoint(net, 4);
    client_desc.server = purr_loopback_address(3);
    client_desc.cookie = status.cookie;
    client = purr_client_create(&client_desc, now);
    for (int i = 0; i < 240; i++) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        purr_client_update(client, now);
    }
    PURR_CHECK(purr_client_status_of(client).state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_client_status_of(client).player.id == 65536u);
    PURR_CHECK(((const purr_world *)purr_server_world(server))->Match.joined == 1);
    purr_client_destroy(client);
    for (int i = 0; i < 90; i++) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
    }
    PURR_CHECK(((const purr_world *)purr_server_world(server))->Match.left == 1);
    PURR_CHECK(((const purr_world *)purr_server_world(server))->Match.audience.players2047 == 0);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    purr_world_free(initial);
    free(initial); free(digests); free(identities);
}

PURR_TEST(players_ceiling_rejects_larger_handwritten_games)
{
    purr_game game = purr_game_api;
    game.max_players = PURR_PLAYERS_MOST + 1u;
    PURR_CHECK(purr_server_create(&(purr_server_desc){.game = &game}, 0.0) == NULL);
    PURR_CHECK(purr_client_create(&(purr_client_desc){.game = &game}, 0.0) == NULL);
    game.max_players = PURR_PLAYERS_MOST;
    game.max_input_bytes = UINT32_MAX;
    PURR_CHECK(purr_server_create(&(purr_server_desc){.game = &game}, 0.0) == NULL);
    PURR_CHECK(purr_client_create(&(purr_client_desc){.game = &game}, 0.0) == NULL);
}
