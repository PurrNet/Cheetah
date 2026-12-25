#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static bool contains(const uint8_t *bytes, uint32_t size, const char *marker)
{
    const size_t n = strlen(marker);
    for (uint32_t i = 0; i + n <= size; ++i) if (!memcmp(bytes + i, marker, n)) return true;
    return false;
}

PURR_TEST(visibility_patches_isolate_both_components_in_either_order_and_with_shared_group)
{
    purr_world server = {0};
    purr_world_init(&server, 0.1f);
    purr_world_tick(&server);
    const purr_entity bids[] = {server.Bids.forward, server.Bids.reverse, server.Bids.shared};
    for (int player = 0; player < 2; ++player) {
        const bool owner = player == 0;
        purr_world client = {0};
        uint32_t size;
        uint8_t *bytes = purr_game_api.client_state(&server, purr_player_from_index(player), &size);
        PURR_CHECK(contains(bytes, size, "SLIP-PRIVATE") == owner);
        PURR_CHECK(contains(bytes, size, "WALLET-PRIVATE") == owner);
        PURR_CHECK(purr_game_api.load_client_state(&client, bytes, size));
        for (int i = 0; i < 3; ++i) {
            PURR_CHECK(purr_has_Bid(&client, bids[i]));
            PURR_CHECK(purr_has_Slip(&client, bids[i]) == owner);
            PURR_CHECK(purr_has_Wallet(&client, bids[i]) == owner);
            PURR_CHECK(purr_get_Slip(&client, bids[i]).limit == (owner ? 300 : 0));
            PURR_CHECK(purr_get_Wallet(&client, bids[i]).budget == (owner ? 1000 : 0));
        }
        PURR_CHECK(purr_has_Bid(&client, server.Bids.reset) == owner);
        PURR_CHECK(purr_has_Slip(&client, server.Bids.reset) == owner);
        PURR_CHECK(!purr_has_Wallet(&client, server.Bids.reset));
        free(bytes);
        purr_world_free(&client);
    }
    purr_world_free(&server);
}

PURR_TEST(visibility_later_join_predicts_shared_draws_but_receives_neither_private_part)
{
    const purr_player_id observer = purr_player_from_index(1), owner = purr_player_from_index(0);
    purr_world server = {0}, guest = {0};
    purr_world_init(&server, 0.1f);
    purr_world_player_joined(&server, observer);
    purr_world_tick(&server);
    uint32_t size;
    uint8_t *bytes = purr_game_api.client_state(&server, observer, &size);
    PURR_CHECK(purr_game_api.load_client_state(&guest, bytes, size));
    free(bytes);

    // Only the join is known. The server hasn't even run the spawn yet.
    purr_world_player_joined(&guest, owner);
    purr_world_tick(&guest);
    const purr_entity predicted = guest.Bids.later;
    const int limit = purr_get_Slip(&guest, predicted).limit;
    const int budget = purr_get_Wallet(&guest, predicted).budget;
    PURR_CHECK(limit >= 1 && limit <= 9 && budget >= 10 && budget <= 30);

    purr_world_player_joined(&server, owner);
    purr_world_tick(&server);
    const purr_entity bid = server.Bids.later;
    bytes = purr_game_api.client_state(&server, observer, &size);
    Slip slip = purr_get_Slip(&server, bid);
    Wallet wallet = purr_get_Wallet(&server, bid);
    PURR_CHECK(slip.limit == limit && wallet.budget == budget);
    slip.limit = 731;
    wallet.budget = 2456;
    PURR_CHECK(purr_set_Slip(&server, bid, slip));
    PURR_CHECK(purr_set_Wallet(&server, bid, wallet));
    uint32_t after_size;
    uint8_t *after = purr_game_api.client_state(&server, observer, &after_size);
    PURR_CHECK(size == after_size && !memcmp(bytes, after, size));
    PURR_CHECK(purr_game_api.load_client_state(&guest, after, after_size));
    PURR_CHECK(purr_has_Bid(&guest, bid) && !purr_has_Slip(&guest, bid) && !purr_has_Wallet(&guest, bid));
    free(after);
    free(bytes);
    bytes = purr_game_api.client_state(&server, owner, &size);
    PURR_CHECK(purr_game_api.load_client_state(&guest, bytes, size));
    PURR_CHECK(purr_get_Slip(&guest, bid).limit == 731 && purr_get_Wallet(&guest, bid).budget == 2456);
    free(bytes);
    purr_world_free(&guest);
    purr_world_free(&server);
}
