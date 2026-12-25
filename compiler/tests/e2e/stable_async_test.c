#include <stdlib.h>
#include "game.h"
#include "purr_test.h"
PURR_TEST(stable_async_births_ignore_hidden_task_slots_and_survive_raw_resume)
{
    purr_world server = {0}, client = {0}, resumed = {0};
    const purr_player_id player = purr_player_from_index(0);
    purr_world_init(&server, 1.0f / 60.0f);
    uint32_t size = 0;
    uint8_t *projection = purr_game_api.client_state(&server, player, &size);
    PURR_CHECK(purr_game_api.load_client_state(&client, projection, size));
    free(projection);
    for (int tick = 0; tick < 8; tick++) {
        purr_world_tick(&server);
        purr_world_tick(&client);
        PURR_CHECK(purr_game_api.client_hash(&server, player) == purr_game_api.client_hash(&client, player));
        if (tick == 0) {
            const uint32_t n = purr_world_pack(&client, NULL, 0);
            uint8_t *bytes = malloc(n);
            PURR_CHECK(bytes && purr_world_pack(&client, bytes, n) == n);
            PURR_CHECK(purr_world_unpack(&resumed, bytes, n));
            free(bytes);
        } else {
            purr_world_tick(&resumed);
            PURR_CHECK(purr_world_hash(&resumed) == purr_world_hash(&client));
        }
        int trails = 0;
        for (uint32_t i = 0; i < server.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&server.entities, i);
            if (!purr_has_Trail(&server, e) || !purr_world_visible(&server, e, player)) continue;
            PURR_CHECK(purr_has_Trail(&client, e));
            const Trail a = purr_get_Trail(&server, e), b = purr_get_Trail(&client, e);
            PURR_CHECK(purr_entity_equal(a.actor, b.actor) && a.ordinal == b.ordinal);
            trails++;
        }
        PURR_CHECK(trails == (tick < 3 ? tick * 2 : 6));
    }
    purr_world_free(&resumed);
    purr_world_free(&client);
    purr_world_free(&server);
}
