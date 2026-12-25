#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

PURR_TEST(asset_sharing_generated_mutation_ownership_and_self_contained_state)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world world = {0}, snapshot = {0}, back = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Probe.checks == 17 && world.Probe.passed == 17);
    purr_world_copy(&snapshot, &world);
    uint32_t size;
    uint8_t *bytes = purr_game_api.pack_delta(&world, NULL, NULL, 0, true, &size);
    PURR_REQUIRE(purr_game_api.unpack_delta(&back, NULL, bytes, size));
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&back));
    free(bytes);
    purr_world_free(&back);
    const uint32_t full_size = purr_world_pack(&world, NULL, 0);
    bytes = malloc(full_size);
    PURR_REQUIRE(purr_world_pack(&world, bytes, full_size) == full_size);
    purr_pack_unload();
    PURR_REQUIRE(purr_world_unpack(&back, bytes, full_size));
    PURR_CHECK(purr_world_hash(&snapshot) == purr_world_hash(&back));
    purr_world_tick(&back);
    PURR_CHECK(back.Probe.checks == 17 && back.Probe.passed == 17);
    free(bytes);
    purr_world_free(&back); purr_world_free(&snapshot); purr_world_free(&world);
}

static uint32_t reference_transfers, full_transfers;
static bool reject_once;

static uint8_t *counted_pack(const void *world, const void *base, const uint8_t *need,
    const uint32_t need_size, const bool assets, uint32_t *size)
{
    if (assets) reference_transfers++; else full_transfers++;
    return purr_game_api.pack_delta(world, base, need, need_size, assets, size);
}

static bool missing_asset_once(void *world, const void *base, const uint8_t *bytes, const uint32_t size)
{
    if (reject_once) { reject_once = false; return false; }
    return purr_game_api.unpack_delta(world, base, bytes, size);
}

// A player joins `game`'s match over a network that loses packets, and is sent its assets as counted_pack counts them
static void join(purr_game game)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    reference_transfers = full_transfers = 0;
    game.pack_delta = counted_pack;
    game.unpack_delta = missing_asset_once;
    purr_loopback *net = purr_loopback_create(17);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03, .jitter = 0.02, .loss = 0.1});
    const purr_server_desc server_desc = {.game = &game, .tick_rate = 60,
        .transports = {purr_loopback_endpoint(net, 1)}};
    purr_server *server = purr_server_create(&server_desc, 0);
    const purr_client_desc client_desc = {.game = &game,
        .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1), .lead = 2};
    purr_client *client = purr_client_create(&client_desc, 0);
    for (uint32_t step = 1; step < 600; step++) {
        const double now = (double)step / 60.0;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
    }
    const purr_client_status status = purr_client_status_of(client);
    PURR_REQUIRE(status.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(status.resyncs == 0 && status.world_resends == 0);
    const purr_world *verified = purr_client_verified_world(client);
    PURR_REQUIRE(verified);
    PURR_CHECK(verified->Probe.checks == 17 && verified->Probe.passed == 17);
    purr_client_destroy(client); purr_server_destroy(server); purr_loopback_destroy(net);
    purr_pack_unload();
}

PURR_TEST(asset_sharing_new_connection_uses_generated_codec_under_loss)
{
    reject_once = true;
    join(purr_game_api);
    PURR_CHECK(reference_transfers > 0 && full_transfers > 0 && !reject_once);
}

// Which pack the match's assets are from is the game's to say. In a library of its own it read the pack with that
// library's engine, and the engine the session is in has none: asked there, no two editors had the same assets
static void another_pack(uint8_t digest[32])
{
    memset(digest, 7, 32);
}

PURR_TEST(asset_sharing_the_game_says_which_pack_it_has)
{
    purr_game game = purr_game_api;
    PURR_REQUIRE(game.pack_digest);
    game.pack_digest = another_pack;
    join(game);
    PURR_CHECK(reference_transfers > 0 && full_transfers == 0);
    game.pack_digest = NULL; // As one with no assets
    join(game);
    PURR_CHECK(reference_transfers == 0 && full_transfers > 0);
}
