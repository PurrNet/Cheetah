#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static bool sees(const purr_world *w, purr_entity e, int player)
{
    return purr_world_visible(w, e, purr_player_from_index(player));
}

static bool sees_secret(const purr_world *w, purr_entity e, int player)
{
    return purr_world_component_visible(w, e, PURR_COMPONENT_ID_Secret, purr_player_from_index(player));
}

static bool has_scene_secret(const uint8_t *bytes, const uint32_t size)
{
    static const char secret[] = "scene-hidden-state";
    for (uint32_t i = 0; i + sizeof secret - 1u <= size; i++)
        if (!memcmp(bytes + i, secret, sizeof secret - 1u)) return true;
    return false;
}

PURR_TEST(visibility_groups_share_audience_and_restrict_components)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    purr_world_tick(&w);
    const purr_entity object = w.Control.object, card = w.Control.card;
    PURR_CHECK(sees(&w, object, 0));
    PURR_CHECK(!sees(&w, object, 32));
    PURR_CHECK(sees(&w, object, 33));
    PURR_CHECK(sees(&w, object, 69));
    PURR_CHECK(!sees(&w, object, 70));
    PURR_CHECK(sees(&w, card, 1));
    PURR_CHECK(sees_secret(&w, card, 0));
    PURR_CHECK(!sees_secret(&w, card, 1));
    PURR_CHECK(purr_has_Secret(&w, card));
    const uint64_t hash = purr_world_hash(&w);
    PURR_CHECK(sees_secret(&w, object, 69));
    PURR_CHECK(purr_world_hash(&w) == hash);
    w.Control.action = 1;
    purr_world_tick(&w);
    PURR_CHECK(!sees(&w, object, 0));
    PURR_CHECK(sees(&w, object, 1));
    w.Control.action = 2;
    purr_world_tick(&w);
    PURR_CHECK(!sees_secret(&w, card, 0));
    PURR_CHECK(!sees_secret(&w, card, 1));
    w.Control.action = 3;
    purr_world_tick(&w);
    PURR_CHECK(sees_secret(&w, card, 0));
    PURR_CHECK(sees_secret(&w, card, 1));
    w.Control.action = 4;
    purr_world_tick(&w);
    PURR_CHECK(!sees(&w, card, 0));
    PURR_CHECK(!sees_secret(&w, card, 0));
    PURR_CHECK(!sees_secret(&w, card, 1));
    purr_world_free(&w);
}

PURR_TEST(visibility_scene_defaults_and_group_state_survive_snapshots_and_packing)
{
    purr_world w = {0}, saved = {0}, restored = {0};
    purr_world_init(&w, 0.1f);
    purr_world_tick(&w);
    PURR_CHECK(sees(&w, w.Control.handCard, 0));
    PURR_CHECK(!sees(&w, w.Control.handCard, 1));
    PURR_CHECK(!sees_secret(&w, w.Control.handCard, 1));
    PURR_CHECK(!sees_secret(&w, w.Control.handCard, 69)); // All cannot widen the scene audience.
    purr_world_copy(&saved, &w);
    const uint64_t hash = purr_world_hash(&w);
    const uint32_t size = purr_world_pack(&w, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_CHECK(bytes != NULL);
    PURR_CHECK(purr_world_pack(&w, bytes, size) == size);
    PURR_CHECK(purr_world_unpack(&restored, bytes, size));
    PURR_CHECK(purr_world_hash(&restored) == hash);
    PURR_CHECK(sees_secret(&restored, restored.Control.card, 0));
    PURR_CHECK(!sees_secret(&restored, restored.Control.card, 1));
    w.Control.action = 1;
    purr_world_tick(&w);
    PURR_CHECK(!sees(&w, w.Control.object, 0));
    PURR_CHECK(sees(&saved, saved.Control.object, 0));
    PURR_CHECK(purr_world_hash(&saved) == hash);
    free(bytes);
    purr_world_free(&restored);
    purr_world_free(&saved);
    purr_world_free(&w);
}

PURR_TEST(visibility_scene_groups_update_roots_contents_and_later_spawns)
{
    purr_world server = {0}, client = {0}, saved = {0};
    purr_world_init(&server, 0.1f);
    const purr_entity scene = server.Control.hand, card = server.Control.handCard;
    PURR_CHECK(sees(&server, scene, 0) && sees_secret(&server, card, 0));
    PURR_CHECK(!sees(&server, scene, 69) && !sees(&server, card, 69));
    purr_world_copy(&saved, &server);
    server.Control.action = 6;
    purr_world_tick(&server);
    PURR_CHECK(!sees(&server, scene, 0) && !sees_secret(&server, card, 0));
    PURR_CHECK(sees(&server, scene, 69) && sees_secret(&server, card, 69));
    PURR_CHECK(sees_secret(&saved, card, 0) && !sees_secret(&saved, card, 69));

    uint32_t size;
    uint8_t *bytes = purr_game_api.client_state(&server, purr_player_from_index(0), &size);
    PURR_REQUIRE(bytes != NULL);
    PURR_CHECK(!has_scene_secret(bytes, size));
    PURR_REQUIRE(purr_game_api.load_client_state(&client, bytes, size));
    free(bytes);
    PURR_CHECK(!purr_entity_alive(&client.entities, scene));
    PURR_CHECK(!purr_entity_alive(&client.entities, card));
    bytes = purr_game_api.client_state(&server, purr_player_from_index(69), &size);
    PURR_REQUIRE(bytes != NULL);
    PURR_CHECK(has_scene_secret(bytes, size));
    PURR_REQUIRE(purr_game_api.load_client_state(&client, bytes, size));
    free(bytes);
    PURR_CHECK(purr_has_Hand(&client, scene) && purr_has_Secret(&client, card));

    server.Control.action = 9;
    purr_world_tick(&server);
    PURR_CHECK(sees(&server, server.Control.laterCard, 69));
    PURR_CHECK(!sees(&server, server.Control.laterCard, 0));
    server.Control.action = 7;
    purr_world_tick(&server);
    PURR_CHECK(sees(&server, scene, 69));
    PURR_CHECK(!sees_secret(&server, card, 69)); // The entity further narrows the scene.
    PURR_CHECK(!sees(&server, card, 0));
    PURR_CHECK(sees(&server, server.Control.laterCard, 69));
    server.Control.action = 2;
    purr_world_tick(&server);
    PURR_CHECK(!sees(&server, scene, 69) && !sees(&server, server.Control.laterCard, 69));
    PURR_CHECK(purr_entity_alive(&server.entities, scene)); // Concealment does not unload.
    server.Control.action = 12;
    purr_world_tick(&server);
    PURR_CHECK(sees(&server, scene, 0) && sees(&server, scene, 69));
    PURR_CHECK(sees(&server, server.Control.laterCard, 0) && sees(&server, server.Control.laterCard, 69));
    PURR_CHECK(sees_secret(&server, card, 0) && !sees_secret(&server, card, 69));
    purr_world_free(&saved);
    purr_world_free(&client);
    purr_world_free(&server);
}

PURR_TEST(visibility_scene_policy_exists_before_initialization_journals)
{
    purr_world server = {0};
    purr_event_log events[PURR_GAME_PLAYERS] = {{0}};
    purr_world_init(&server, 0.1f);
    server.Control.action = 11;
    purr_game_api.tick_client_events(&server, NULL, events, NULL);
    PURR_CHECK(events[0].count >= 2); // Both the root and its initialized contents.
    for (uint32_t i = 1; i < PURR_GAME_PLAYERS; i++) PURR_CHECK(events[i].count == 0);
    for (uint32_t i = 0; i < PURR_GAME_PLAYERS; i++) purr_event_log_free(&events[i]);
    purr_world_free(&server);
}
