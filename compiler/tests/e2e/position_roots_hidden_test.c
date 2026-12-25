// A recipient who can't see an entity's parent reads the entity's position as the server does, bit for bit
// (position_roots_hidden.purr): through an anchor where the hidden entities above it hold a Transform, and as its
// localPosition, with no anchor, where they hold none.

#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static bool same_bits(const purr_float3 a, const purr_float3 b)
{
    return memcmp(&a.x, &b.x, sizeof a.x) == 0 && memcmp(&a.y, &b.y, sizeof a.y) == 0 && memcmp(&a.z, &b.z, sizeof a.z) == 0;
}

PURR_TEST(position_roots_hidden_parents_leave_positions_as_the_servers)
{
    static purr_world server, client;
    purr_world_init(&server, 0.1f);
    for (int i = 0; i < 3; i++) purr_world_tick(&server);
    const purr_entity box = server.Probe.box, buoy = server.Probe.buoy;
    const Box boxed = purr_get_Box(&server, box), buoyed = purr_get_Box(&server, buoy);
    // On the server: the box is under a shelf that holds no Transform, the buoy under a pier that holds one
    const Transform pier = purr_get_Transform(&server, server.Probe.pier);
    const purr_float4x4 above = purr_trs_f4x4(pier.localPosition, purr_normalize_q(pier.localRotation), pier.localScale);
    PURR_CHECK(same_bits(boxed.at, purr_f3(-0.0f, 2.0f, -0.0f)) && same_bits(boxed.at, boxed.matrix));
    PURR_CHECK(same_bits(buoyed.at, purr_transform_f4x4(above, purr_f3(-0.0f, -1.5f, -0.0f))) && same_bits(buoyed.at, buoyed.matrix));
    PURR_CHECK(same_bits(buoyed.at, purr_f3(-0.0f, -1.5f, -0.0f)));

    // What the first player has: neither parent, the buoy's anchor, and none for the box
    const purr_player_id player = purr_player_from_index(0);
    uint32_t size;
    uint8_t *bytes = purr_game_api.client_state(&server, player, &size);
    PURR_REQUIRE(bytes != NULL && purr_game_api.load_client_state(&client, bytes, size));
    free(bytes);
    PURR_CHECK(!purr_entity_alive(&client.entities, server.Probe.shelf) && !purr_entity_alive(&client.entities, server.Probe.pier));
    PURR_CHECK(purr_entity_alive(&client.entities, box) && purr_entity_alive(&client.entities, buoy));
    PURR_CHECK(purr_map_count(client.purr_visibility_state.anchors) == 1);
    PURR_CHECK(purr_game_api.client_hash(&server, player) == purr_game_api.client_hash(&client, player));

    // ...and its own ticks read both where the server's do
    purr_world_tick(&server);
    purr_world_tick(&client);
    const Box seen = purr_get_Box(&client, box), floated = purr_get_Box(&client, buoy);
    PURR_CHECK(same_bits(seen.at, purr_get_Box(&server, box).at) && same_bits(seen.matrix, seen.at));
    PURR_CHECK(same_bits(floated.at, purr_get_Box(&server, buoy).at) && same_bits(floated.matrix, floated.at));
    PURR_CHECK(same_bits(seen.at, purr_f3(-0.0f, 2.0f, -0.0f)) && same_bits(floated.at, purr_f3(-0.0f, -1.5f, -0.0f)));
    PURR_CHECK(purr_game_api.client_hash(&server, player) == purr_game_api.client_hash(&client, player));
    purr_world_free(&client);
    purr_world_free(&server);
}
