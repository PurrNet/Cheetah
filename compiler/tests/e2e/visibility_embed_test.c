#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/embed_game.h"
#include "purr_test.h"

extern const purr_embed_game purr_game_embed;

static uint32_t get_u32(const uint8_t *p)
{
    uint32_t v;
    memcpy(&v, p, sizeof v);
    return v;
}

// Reused packet bytes match a freshly built packet everywhere except the per-packet change stamps
static void check_packets_same(const purr_packet *kept, const purr_packet *fresh)
{
    PURR_REQUIRE(kept->size == fresh->size && kept->size >= PURR_PACKET_HEADER);
    PURR_CHECK(memcmp(kept->bytes, fresh->bytes, PURR_PACKET_HEADER - 4u) == 0);
    const uint32_t entities = get_u32(kept->bytes + 36u);
    PURR_REQUIRE(PURR_PACKET_HEADER + entities * PURR_PACKET_ENTITY <= kept->size);
    PURR_CHECK(memcmp(kept->bytes + PURR_PACKET_HEADER, fresh->bytes + PURR_PACKET_HEADER,
                      (size_t)entities * PURR_PACKET_ENTITY) == 0);
    uint32_t at = PURR_PACKET_HEADER + entities * PURR_PACKET_ENTITY;
    while (at < kept->size) {
        const uint32_t aligned = (at + 7u) & ~7u;
        if (aligned >= kept->size) {
            at = kept->size;
            break;
        }
        at = aligned;
        PURR_REQUIRE(at + PURR_PACKET_SECTION <= kept->size);
        PURR_CHECK(memcmp(kept->bytes + at, fresh->bytes + at, PURR_PACKET_SECTION - 4u) == 0);
        const uint32_t body = get_u32(kept->bytes + at + 16u);
        at += PURR_PACKET_SECTION;
        PURR_REQUIRE(at + body <= kept->size);
        PURR_CHECK(memcmp(kept->bytes + at, fresh->bytes + at, body) == 0);
        at += body;
    }
    PURR_CHECK(at == kept->size);
}

static uint32_t packet_entity_count(const purr_packet *p)
{
    return get_u32(p->bytes + 36u);
}

static void check_view(purr_packet *kept, const purr_world *w, const purr_world *prev, const float alpha, const purr_local *local,
                       uint32_t *out_entities)
{
    purr_game_embed.view(w, prev, alpha, local, 0, kept);
    purr_packet fresh = {0};
    purr_game_embed.view(w, prev, alpha, local, 0, &fresh);
    check_packets_same(kept, &fresh);
    if (out_entities) *out_entities = packet_entity_count(kept);
    purr_packet_free(&fresh);
}

PURR_TEST(visibility_embed_client_view_kept_parts_match_fresh_across_hide_and_reveal)
{
    purr_world server = {0};
    purr_world_init(&server, 1.0f / 60.0f);
    purr_world_tick(&server);

    uint32_t state_size = 0;
    uint8_t *state = purr_game_api.client_state(&server, purr_player_from_index(0), &state_size);
    PURR_REQUIRE(state != NULL && state_size > 0);

    purr_world client = {0}, prev = {0};
    PURR_REQUIRE(purr_game_api.load_client_state(&client, state, state_size));
    free(state);
    (void)purr_world_hash(&client);
    purr_world_copy(&prev, &client);

    purr_local local = {0};
    purr_local_init(&local);
    purr_packet kept = {0};

    // Phase 0: client with zero hidden entities across multiple ticks and alphas (reuses kept entities, rows and Transform path)
    uint32_t base_entities = 0, count = 0;
    check_view(&kept, &client, &prev, 0.25f, &local, &base_entities);
    PURR_CHECK(base_entities >= 7u);
    check_view(&kept, &client, &prev, 0.75f, &local, &count);
    PURR_CHECK(count == base_entities);

    purr_world_copy(&prev, &client);
    purr_world_tick(&client);
    (void)purr_world_hash(&client);
    check_view(&kept, &client, &prev, 0.5f, &local, &count);
    PURR_CHECK(count == base_entities);
    // Kept entities path must engage when no entities are hidden and entity table is unchanged
    PURR_CHECK(kept.entities_from != 0);

    // Phase 1: client spawns a hidden entity -> switches to hidden-entity path without leaking it
    purr_world_copy(&prev, &client);
    client.Mode.phase = 1;
    purr_world_tick(&client);
    client.Mode.phase = 0;
    (void)purr_world_hash(&client);
    check_view(&kept, &client, &prev, 0.5f, &local, &count);
    PURR_CHECK(count == base_entities && kept.entities_from == 0);

    // Another tick while hidden entity remains present
    purr_world_copy(&prev, &client);
    purr_world_tick(&client);
    (void)purr_world_hash(&client);
    check_view(&kept, &client, &prev, 0.5f, &local, &count);
    PURR_CHECK(count == base_entities && kept.entities_from == 0);

    // Phase 2: destroy hidden entity -> transitions back to zero hidden entities and re-enables kept parts
    purr_world_copy(&prev, &client);
    client.Mode.phase = 2;
    purr_world_tick(&client);
    client.Mode.phase = 0;
    (void)purr_world_hash(&client);
    check_view(&kept, &client, &prev, 0.5f, &local, &count);
    PURR_CHECK(count == base_entities && kept.entities_from != 0);

    // Phase 3: hide HiddenRoom scene root -> hides both scene root and its child entity
    purr_world_copy(&prev, &client);
    client.Mode.phase = 3;
    purr_world_tick(&client);
    client.Mode.phase = 0;
    (void)purr_world_hash(&client);
    check_view(&kept, &client, &prev, 0.5f, &local, &count);
    PURR_CHECK(count < base_entities && kept.entities_from == 0);

    // Phase 4: reveal HiddenRoom scene root again -> entities reappear and match fresh packet
    purr_world_copy(&prev, &client);
    client.Mode.phase = 4;
    purr_world_tick(&client);
    client.Mode.phase = 0;
    (void)purr_world_hash(&client);
    check_view(&kept, &client, &prev, 0.5f, &local, &count);
    PURR_CHECK(count == base_entities && kept.entities_from != 0);

    // One more tick with kept parts active again
    purr_world_copy(&prev, &client);
    purr_world_tick(&client);
    (void)purr_world_hash(&client);
    check_view(&kept, &client, &prev, 0.5f, &local, &count);
    PURR_CHECK(count == base_entities && kept.entities_from != 0);

    purr_packet_free(&kept);
    purr_local_free(&local);
    purr_world_free(&prev);
    purr_world_free(&client);
    purr_world_free(&server);
}
