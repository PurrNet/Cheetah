#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "purr_test.h"

// How many times a player joined and left since the last tick. The top bit says they were in the match before
// (PlayerJoined.rejoined), and stays.
static uint64_t joins_and_leaves(const purr_world *w, const int32_t slot)
{
    PURR_CHECK(w->purr_lifecycle_occurrences[slot] >> 63u);
    return w->purr_lifecycle_occurrences[slot] & ~(UINT64_C(1) << 63u);
}

PURR_TEST(stable_entities_survive_projection_and_private_spawns)
{
    purr_world server = {0}, client = {0};
    const purr_player_id player = purr_player_from_index(0);
    purr_world_init(&server, 1.0f / 60.0f);
    for (int tick = 0; tick < 40; tick++) {
        uint32_t size = 0;
        uint8_t *bytes = purr_game_api.client_state(&server, player, &size);
        PURR_CHECK(purr_game_api.load_client_state(&client, bytes, size));
        free(bytes);
        PURR_CHECK(server.purr_identity_clock == client.purr_identity_clock);
        purr_world_tick(&server);
        purr_world_tick(&client);
        PURR_CHECK(purr_game_api.client_hash(&server, player) == purr_game_api.client_hash(&client, player));
        purr_text_use(&server.heap, NULL);
        PURR_CHECK(purr_list_count(server.Order.query) == 2);
        purr_text_use(&client.heap, NULL);
        PURR_CHECK(purr_list_count(client.Order.query) == 2);
        purr_text_use(&server.heap, NULL);
        PURR_CHECK(purr_list_count(server.Order.events) == 2);
        purr_entity previous = {0};
        for (int i = 0; i < 2; i++) {
            purr_text_use(&server.heap, NULL);
            const purr_entity a = *(const purr_entity *)purr_list_at(server.Order.query, i, sizeof(purr_entity));
            purr_text_use(&client.heap, NULL);
            const purr_entity b = *(const purr_entity *)purr_list_at(client.Order.query, i, sizeof(purr_entity));
            PURR_CHECK(purr_entity_equal(a, b));
            PURR_CHECK(i == 0 || purr_entity_compare(previous, a) < 0);
            previous = a;
        }
        int public_shots = 0;
        for (uint32_t i = 0; i < server.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&server.entities, i);
            if (!purr_has_Shot(&server, e) || !purr_world_visible(&server, e, player)) continue;
            PURR_CHECK(purr_has_Shot(&client, e));
            const Shot a = purr_get_Shot(&server, e), b = purr_get_Shot(&client, e);
            PURR_CHECK(purr_entity_equal(a.shooter, b.shooter) && a.tick == b.tick && a.kind == b.kind);
            public_shots++;
        }
        PURR_CHECK(public_shots == 6);
    }
    purr_world_free(&client);
    purr_world_free(&server);
}

PURR_TEST(stable_entities_repeated_public_lifecycle_same_clock)
{
    purr_world a = {0}, b = {0};
    purr_world_init(&a, 1.0f / 60.0f);
    purr_world_init(&b, 1.0f / 60.0f);
    const purr_player_id p = purr_player_from_index(0), q = purr_player_from_index(1);
    purr_world_player_joined(&a, p);
    purr_world_player_joined(&b, p);
    purr_world_player_joined(&a, q);
    purr_world_player_joined(&b, q);
    purr_world_player_left(&a, p);
    purr_world_player_left(&b, p);
    purr_world_player_joined(&a, p);
    purr_world_player_joined(&b, p);
    PURR_CHECK(joins_and_leaves(&a, 0) == 3 && joins_and_leaves(&a, 1) == 1);
    purr_world_tick(&a);
    purr_world_tick(&b);
    int tickets = 0;
    for (uint32_t i = 0; i < a.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&a.entities, i);
        if (!purr_has_Ticket(&a, e)) continue;
        PURR_CHECK(purr_has_Ticket(&b, e));
        tickets++;
    }
    PURR_CHECK(tickets == 3);
    PURR_CHECK(joins_and_leaves(&a, 0) == 0 && joins_and_leaves(&a, 1) == 0);
    purr_world_free(&a);
    purr_world_free(&b);
}
