// Exercises route_all_sum/route_all_seen in heapy worlds across audience transitions,
// component denials, holes, reused rows, scene visibility toggles, snaps and rollbacks.
// The _checked variant runs with PURR_CLIENT_SPANS_CHECK verifying every hash twice.

#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

extern const purr_game purr_game_api;

enum { PLAYERS = PURR_GAME_PLAYERS };

static void verify_all(const purr_world *w)
{
    purr_player_id recs[PLAYERS + 3];
    uint64_t hashes[PLAYERS + 3];
    for (int i = 0; i < PLAYERS; i++) recs[i] = purr_player_from_index(i);
    recs[PLAYERS] = purr_player_from_index(0); // duplicate
    recs[PLAYERS + 1] = purr_player_from_index(PLAYERS); // server slot
    recs[PLAYERS + 2] = (purr_player_id){99}; // invalid
    purr_game_api.client_hashes(w, recs, PLAYERS + 3, hashes, NULL);
    PURR_CHECK(hashes[PLAYERS] == hashes[0]);
    for (int i = 0; i < PLAYERS; i++) {
        const purr_player_id player = purr_player_from_index(i);
        uint32_t size = 0;
        uint8_t *bytes = purr_game_api.client_state(w, player, &size);
        PURR_REQUIRE(bytes != NULL);
        purr_world client = {0};
        PURR_REQUIRE(purr_game_api.load_client_state(&client, bytes, size));
        PURR_CHECK(purr_game_api.client_hash(&client, player) == hashes[i]);
        PURR_CHECK(purr_game_api.client_hash(w, player) == hashes[i]);
        purr_world_free(&client);
        free(bytes);
    }
}

PURR_TEST(visibility_route_all_transitions_and_rollback)
{
    purr_world w = {0}, snap = {0};
    purr_world_init(&w, 0.1f);
    purr_world_tick(&w);
    verify_all(&w);

    for (int step = 1; step <= 5; step++) {
        if (step == 3) purr_world_copy(&snap, &w);
        w.Control.step = step;
        purr_world_tick(&w);
        verify_all(&w);
    }

    // Snap an entity on the live world and verify hash changes
    const uint64_t before = purr_game_api.client_hash(&w, purr_player_from_index(0));
    purr_entity_snap(&w.entities, w.Control.items.at[3]);
    PURR_CHECK(purr_game_api.client_hash(&w, purr_player_from_index(0)) != before);
    verify_all(&w);

    // Roll back to snapshot before step 3 and re-run a different step sequence
    purr_world_copy(&w, &snap);
    verify_all(&w);
    w.Control.step = 5;
    purr_world_tick(&w);
    verify_all(&w);

    purr_world_free(&snap);
    purr_world_free(&w);
}
