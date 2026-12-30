#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

extern uint32_t visibility_present_rows;
extern uint32_t visibility_absent_rows;

void CheckPropertyPosition(purr_float3 expected, purr_float3 actual)
{
    PURR_CHECK(!memcmp(&expected, &actual, sizeof expected));
}

static uint8_t *project(const purr_world *w, int player, uint32_t *size)
{
    return purr_game_api.client_state(w, purr_player_from_index(player), size);
}

static bool contains(const uint8_t *bytes, uint32_t size, const char *text)
{
    const size_t count = strlen(text);
    for (uint32_t i = 0; (uint64_t)i + count <= size; i++) if (!memcmp(bytes + i, text, count)) return true;
    return false;
}

static unsigned private_resident_packs;

static void pack_private_resident(void *context, const purr_resident *resident, purr_writer *out)
{
    (void)context; (void)resident;
    private_resident_packs++;
    static const char marker[] = "PRIVATE-OPAQUE-COLLIDERS-DO-NOT-TRANSMIT";
    purr_write_bytes(out, marker, sizeof marker);
}

PURR_TEST(visibility_projection_omits_secrets_and_uses_normal_component_presence)
{
    purr_world server = {0}, client = {0};
    purr_world_init(&server, 0.1f);
    purr_world_tick(&server);
    uint32_t size;
    uint8_t *bytes = project(&server, 1, &size);
    PURR_CHECK(!contains(bytes, size, "PRIVATE-CARD-DO-NOT-TRANSMIT"));
    PURR_CHECK(contains(bytes, size, "nested-public"));
    PURR_CHECK(purr_game_api.load_client_state(&client, bytes, size));
    PURR_CHECK(purr_has_PublicState(&client, server.Control.card));
    PURR_CHECK(!purr_has_Secret(&client, server.Control.card));
    PURR_CHECK(!purr_entity_alive(&client.entities, server.Control.chunk));
    PURR_CHECK(purr_entity_alive(&client.entities, server.Control.player));
    PURR_CHECK(purr_has_Secret(&client, server.Control.player));
    PURR_CHECK(purr_get_Secret(&client, server.Control.card).code == 0);
    const uint64_t permitted_hash = purr_game_api.client_hash(&server, purr_player_from_index(1));
    if (permitted_hash != UINT64_C(0xcffd9f5fd8c1e270)) printf("    permitted hash 0x%016llx\n", (unsigned long long)permitted_hash);
    PURR_CHECK(permitted_hash == UINT64_C(0xfb96027f537cbbbd));
    PURR_CHECK(purr_game_api.client_hash(&server, purr_player_from_index(1)) == purr_game_api.client_hash(&client, purr_player_from_index(1)));
    visibility_present_rows = visibility_absent_rows = 0;
    purr_world_tick(&client);
    PURR_CHECK(visibility_present_rows == 1);
    PURR_CHECK(visibility_absent_rows == 5);
    PURR_CHECK(client.Control.known == 1);
    PURR_CHECK(client.Control.missing == 5);
    free(bytes);
    purr_world_free(&client);
    purr_world_free(&server);
}

PURR_TEST(visibility_projection_canonicalizes_heap_offsets_and_grid_insertion_order)
{
    purr_world a = {0}, b = {0}, client = {0};
    purr_world_init(&a, 0.1f);
    purr_world_init(&b, 0.1f);
    b.Control.reverse = true;
    purr_world_tick(&a);
    purr_world_tick(&b);
    PURR_CHECK(purr_world_hash(&a) != purr_world_hash(&b));
    uint32_t as, bs;
    uint8_t *ab = project(&a, 0, &as), *bb = project(&b, 0, &bs);
    PURR_CHECK(as == bs && memcmp(ab, bb, as) == 0);
    PURR_CHECK(purr_game_api.load_client_state(&client, ab, as));
    uint32_t cs;
    uint8_t *cb = project(&client, 0, &cs);
    PURR_CHECK(cs == as && memcmp(cb, ab, as) == 0);
    purr_text_use(&client.heap, NULL);
    const PublicState state = purr_get_PublicState(&client, client.Control.card);
    const purr_grid_dir *directory = purr_grid_dir_of(state.cells);
    PURR_CHECK(directory && directory->records == 4);
    free(cb); free(bb); free(ab);
    purr_world_free(&client);
    purr_world_free(&b);
    purr_world_free(&a);
}

PURR_TEST(visibility_projection_rejects_truncation_and_preserves_existing_world)
{
    purr_world server = {0}, client = {0};
    purr_world_init(&server, 0.1f);
    purr_world_tick(&server);
    uint32_t size;
    uint8_t *bytes = project(&server, 1, &size);
    PURR_CHECK(purr_game_api.load_client_state(&client, bytes, size));
    const uint64_t hash = purr_world_hash(&client);
    const uint32_t cuts[] = {0, 1, 7, 8, 16, 64, 256, size / 2, size - 1};
    for (unsigned i = 0; i < sizeof cuts / sizeof cuts[0]; i++) {
        PURR_CHECK(!purr_game_api.load_client_state(&client, bytes, cuts[i]));
        PURR_CHECK(purr_world_hash(&client) == hash);
    }
    bytes[4] = 0;
    PURR_CHECK(!purr_game_api.load_client_state(&client, bytes, size));
    PURR_CHECK(purr_world_hash(&client) == hash);
    free(bytes);
    purr_world_free(&client);
    purr_world_free(&server);
}

PURR_TEST(visibility_projection_keeps_filtered_sibling_links_and_hidden_scenes_absent)
{
    purr_world server = {0}, client = {0};
    purr_world_init(&server, 0.1f);
    purr_world_tick(&server);
    uint32_t size;
    uint8_t *bytes = project(&server, 0, &size);
    PURR_CHECK(purr_game_api.load_client_state(&client, bytes, size));
    PURR_CHECK(!purr_entity_alive(&client.entities, server.Control.middle));
    PURR_CHECK(purr_entity_alive(&client.entities, server.Control.first));
    PURR_CHECK(purr_entity_alive(&client.entities, server.Control.last));
    client.Control.destroyRoot = true;
    purr_world_tick(&client);
    PURR_CHECK(!purr_entity_alive(&client.entities, server.Control.root));
    PURR_CHECK(!purr_entity_alive(&client.entities, server.Control.first));
    PURR_CHECK(!purr_entity_alive(&client.entities, server.Control.last));
    free(bytes);
    server.Control.hideMain = true;
    purr_world_tick(&server);
    bytes = project(&server, 0, &size);
    PURR_CHECK(purr_game_api.load_client_state(&client, bytes, size));
    PURR_CHECK(purr_world_entity_count(&client) == 0);
    PURR_CHECK(!purr_world_ended(&client));
    purr_world_tick(&client);
    PURR_CHECK(purr_world_entity_count(&client) == 0);
    free(bytes);
    purr_world_free(&client);
    purr_world_free(&server);
}

PURR_TEST(visibility_projection_keeps_large_logical_ids_in_dense_storage_and_raw_roundtrips)
{
    purr_world server = {0}, client = {0}, restored = {0};
    purr_world_init(&server, 0.1f);
    purr_world_tick(&server);
    uint32_t size;
    uint8_t *bytes = project(&server, 1, &size);
    const purr_entity card = server.Control.card;
    uint8_t pattern[sizeof(purr_entity) * 2u + sizeof(uint32_t)];
    purr_writer match = {pattern, sizeof pattern, 0, false, false};
    purr_write_u64(&match, card.birth);
    purr_write_u64(&match, card.lineage);
    purr_write_u32(&match, 0);
    const purr_entity main = purr_entity_in_slot(&server.entities, 0);
    purr_write_u64(&match, main.birth);
    purr_write_u64(&match, main.lineage);
    uint32_t offset = UINT32_MAX, found = 0;
    for (uint32_t i = 0; (uint64_t)i + sizeof pattern <= size; i++) if (!memcmp(bytes + i, pattern, sizeof pattern)) { offset = i; found++; }
    PURR_REQUIRE(found == 1);
    const purr_entity high = {card.birth, UINT64_MAX - 19u};
    memcpy(bytes + offset, &high, sizeof high);
    PURR_CHECK(purr_game_api.load_client_state(&client, bytes, size));
    PURR_CHECK(purr_entity_alive(&client.entities, high));
    PURR_CHECK(purr_has_PublicState(&client, high));
    PURR_CHECK(!purr_has_Secret(&client, high));
    PURR_CHECK(client.entities.pages == 1 && client.entities.next_unused < 32);
    const uint64_t hash = purr_world_hash(&client);
    const uint32_t packed = purr_world_pack(&client, NULL, 0);
    uint8_t *raw = malloc(packed);
    PURR_CHECK(raw != NULL);
    PURR_CHECK(purr_world_pack(&client, raw, packed) == packed);
    PURR_CHECK(purr_world_unpack(&restored, raw, packed));
    PURR_CHECK(purr_world_hash(&restored) == hash);
    PURR_CHECK(purr_has_PublicState(&restored, high));
    const purr_entity predicted = purr_entity_create_key(&client.entities,
        (purr_entity){client.purr_identity_clock, UINT64_C(0xf83c25aa7149d3eb)});
    PURR_CHECK(!purr_entity_equal(predicted, high) && purr_entity_alive(&client.entities, high));
    free(raw); free(bytes);
    purr_world_free(&restored);
    purr_world_free(&client);
    purr_world_free(&server);
}

PURR_TEST(visibility_projection_does_not_send_hidden_players_or_private_component_inputs)
{
    purr_world server = {0};
    purr_world_init(&server, 0.1f);
    purr_world_tick(&server);
    Controls input = {.fire = true, .secretChoice = 77};
    purr_game_api.filter_client_input(&server, purr_player_from_index(0), 1, &input);
    PURR_CHECK(!input.fire && input.secretChoice == 0);
    input = (Controls){.fire = true, .secretChoice = 88};
    purr_game_api.filter_client_input(&server, purr_player_from_index(1), 0, &input);
    PURR_CHECK(!input.fire && input.secretChoice == 0);
    input = (Controls){.fire = true, .secretChoice = 99};
    purr_game_api.filter_client_input(&server, purr_player_from_index(1), 1, &input);
    PURR_CHECK(input.fire && input.secretChoice == 99);
    purr_world_free(&server);
}

PURR_TEST(visibility_projection_keeps_opaque_residents_authoritative_and_private)
{
    purr_world server = {0}, client = {0};
    purr_world_init(&server, 0.1f);
    purr_world_tick(&server);
    const purr_player_id player = purr_player_from_index(1);
    const uint64_t before = purr_game_api.client_hash(&server, player);
    const purr_resident_kind kind = {.name = "visibility-projection-private", .pack = pack_private_resident};
    server.PrivateCache.state.kind = purr_resident_register(&kind);
    server.PrivateCache.state.stamp = 123;
    server.PrivateCache.state.digest = 456;
    purr_writer reference = {.grows = true};
    purr_resident_pack(&server.PrivateCache.state, &reference);
    PURR_CHECK(contains(reference.data, reference.size, "PRIVATE-OPAQUE-COLLIDERS-DO-NOT-TRANSMIT"));
    private_resident_packs = 0;
    uint32_t size;
    uint8_t *bytes = project(&server, 1, &size);
    PURR_CHECK(private_resident_packs == 0);
    PURR_CHECK(!contains(bytes, size, "PRIVATE-OPAQUE-COLLIDERS-DO-NOT-TRANSMIT"));
    PURR_CHECK(purr_game_api.client_hash(&server, player) == before);
    PURR_CHECK(purr_game_api.load_client_state(&client, bytes, size));
    PURR_CHECK(client.PrivateCache.state.kind == 0 && client.PrivateCache.state.pages == NULL);
    free(reference.data); free(bytes);
    purr_world_free(&client);
    purr_world_free(&server);
}

PURR_TEST(visibility_projection_preserves_exact_affine_placement_at_hidden_boundaries)
{
    for (int hidden_component = 0; hidden_component < 2; hidden_component++) {
        purr_world server = {0}, client = {0}, copy = {0};
        purr_world_init(&server, 0.1f);
        Transform parent = purr_get_Transform(&server, server.Control.root);
        parent.localPosition = purr_f3(17001.5f, 23.25f, -75.5f);
        parent.localScale = purr_f3(2, 3, 4);
        parent.localRotation = purr_euler_q(purr_f3(0.3f, 0.7f, -0.2f));
        purr_set_Transform(&server, server.Control.root, parent);
        Transform child = purr_get_Transform(&server, server.Control.first);
        child.localPosition = purr_f3(5, 7, 11);
        child.localScale = purr_f3(0.7f, 1.3f, 2.1f);
        child.localRotation = purr_euler_q(purr_f3(-0.4f, 0.2f, 0.5f));
        purr_set_Transform(&server, server.Control.first, child);
        server.Placement.hideRoot = !hidden_component;
        server.Placement.hideRootTransform = hidden_component != 0;
        purr_world_tick(&server);
        const purr_float4x4 matrix = server.Placement.firstMatrix;
        uint32_t size;
        uint8_t *bytes = project(&server, 0, &size);
        PURR_REQUIRE(purr_game_api.load_client_state(&client, bytes, size));
        PURR_CHECK(purr_has_Transform(&client, client.Control.first));
        PURR_CHECK(!purr_has_Transform(&client, client.Control.root));
        PURR_CHECK(purr_entity_alive(&client.entities, client.Control.root) == (hidden_component != 0));
        PURR_CHECK(purr_map_count(client.purr_visibility_state.anchors) == 2);
        PURR_CHECK(purr_game_api.client_hash(&server, purr_player_from_index(0)) == purr_game_api.client_hash(&client, purr_player_from_index(0)));
        purr_world_copy(&copy, &client);
        purr_world_tick(&client);
        PURR_CHECK(!memcmp(&client.Placement.firstMatrix, &matrix, sizeof matrix));
        purr_world_tick(&copy);
        PURR_CHECK(!memcmp(&copy.Placement.firstMatrix, &matrix, sizeof matrix));
        client.Placement.detachFirst = true;
        purr_world_tick(&client);
        PURR_CHECK(purr_map_count(client.purr_visibility_state.anchors) == 1);
        purr_world_tick(&client);
        const purr_float4x4 local = purr_trs_f4x4(child.localPosition, purr_normalize_q(child.localRotation), child.localScale);
        PURR_CHECK(!memcmp(&client.Placement.firstMatrix, &local, sizeof local));
        free(bytes);
        purr_world_free(&copy);
        purr_world_free(&client);
        purr_world_free(&server);
    }
}

// A repair of what changed (purr_game.client_changes), in a game with transform hierarchies: the links and anchors
// a recipient has come as one section, whole, so changes to them alone (a parent hidden, its children anchored; a
// child detached) repair as surely as changes to records, and the world comes out as a whole projection's load would.
// The changes are worked out twice: before the server's tick has a check, every row read, and after it, from what
// the check kept of each row, as a session works them out; both alike, byte for byte
static bool repaired_by_changes(const purr_world *base, const purr_world *server, const purr_world *client, purr_world *out)
{
    const purr_player_id recipient = purr_player_from_index(0);
    uint32_t changed = 0, again_size = 0;
    purr_writer plan_w = {0}, now_w = {0}, was_w = {0};
    const bool made = purr_game_api.client_changes(server, base, server, recipient, purr_game_api.client_rows(base), NULL, NULL, &plan_w, &now_w, &was_w, &changed, NULL);
    uint8_t *plan = made ? plan_w.data : NULL, *now = now_w.data, *was = was_w.data;
    const uint32_t plan_size = plan_w.size, now_size = now_w.size, was_size = was_w.size;
    if (!made) free(plan_w.data);
    (void)purr_game_api.client_hash(server, recipient); // The tick's check, which keeps what each row came to
    purr_writer kept_plan = {0}, kept_now = {0}, kept_was = {0};
    const bool kept_made = purr_game_api.client_changes(server, base, server, recipient, purr_game_api.client_rows(base), NULL, NULL, &kept_plan, &kept_now, &kept_was, &changed, NULL);
    bool ok = plan && kept_made && kept_plan.size == plan_size && !memcmp(kept_plan.data, plan, plan_size) && kept_now.size == now_size
              && !memcmp(kept_now.data, now, now_size) && kept_was.size == was_size && !memcmp(kept_was.data, was, was_size);
    free(kept_plan.data);
    free(kept_now.data);
    free(kept_was.data);
    uint8_t *again = plan ? purr_game_api.client_changes_base(client, recipient, plan, plan_size, &again_size, NULL) : NULL;
    // The recipient makes `was` again from the world it confirmed, byte for byte
    ok = ok && again && again_size == was_size && !memcmp(again, was, was_size);
    purr_world_copy(out, client);
    ok = ok && purr_game_api.apply_client_changes(out, plan, plan_size, now, now_size, was, was_size);
    ok = ok && purr_game_api.client_hash(out, recipient) == purr_game_api.client_hash(server, recipient);
    // ...and the world is the one a whole projection loads, hash and links alike
    uint32_t size;
    uint8_t *bytes = project(server, 0, &size);
    purr_world whole = {0};
    ok = ok && purr_game_api.load_client_state(&whole, bytes, size);
    ok = ok && purr_game_api.client_hash(&whole, recipient) == purr_game_api.client_hash(out, recipient);
    uint32_t from_out = 0;
    uint8_t *again_bytes = ok ? project(out, 0, &from_out) : NULL;
    ok = ok && from_out == size && !memcmp(again_bytes, bytes, size);
    free(again_bytes);
    free(bytes);
    purr_world_free(&whole);
    free(plan);
    free(now);
    free(was);
    free(again);
    return ok;
}

// What the hashes kept of a world's rows is that world's alone: a world made where a freed one was, at the tick the
// first was hashed at and with no check since, has its rows read, not told what the first one's came to. Here the
// first world's kept rows have the root, which the second has hidden from the recipient since
PURR_TEST(visibility_projection_changes_forget_a_freed_worlds_rows)
{
    purr_world server = {0}, base = {0}, client = {0}, repaired = {0};
    purr_world_init(&server, 0.1f);
    purr_world_tick(&server);
    purr_world_tick(&server);
    (void)purr_game_api.client_hash(&server, purr_player_from_index(0));
    const int64_t hashed_at = (int64_t)server.Time.tick;
    purr_world_free(&server);
    purr_world_init(&server, 0.1f);
    purr_world_tick(&server);
    uint32_t size;
    uint8_t *bytes = project(&server, 0, &size);
    PURR_REQUIRE(purr_game_api.load_client_state(&client, bytes, size));
    free(bytes);
    purr_world_copy(&base, &server);
    server.Placement.hideRoot = true;
    purr_world_tick(&server);
    PURR_CHECK((int64_t)server.Time.tick == hashed_at);
    PURR_CHECK(repaired_by_changes(&base, &server, &client, &repaired));
    PURR_CHECK(!purr_entity_alive(&repaired.entities, repaired.Control.root));
    purr_world_free(&repaired);
    purr_world_free(&client);
    purr_world_free(&base);
    purr_world_free(&server);
}

PURR_TEST(visibility_projection_repairs_links_and_anchors_by_changes)
{
    purr_world server = {0}, base = {0}, client = {0}, repaired = {0};
    purr_world_init(&server, 0.1f);
    purr_world_tick(&server);
    uint32_t size;
    uint8_t *bytes = project(&server, 0, &size);
    PURR_REQUIRE(purr_game_api.load_client_state(&client, bytes, size));
    free(bytes);
    // The root hidden from the recipient: it goes, and its children it has become roots with anchors. The tick
    // before was checked, so what was kept of each row is the tick before's, with the root
    (void)purr_game_api.client_hash(&server, purr_player_from_index(0));
    purr_world_copy(&base, &server);
    server.Placement.hideRoot = true;
    purr_world_tick(&server);
    PURR_CHECK(repaired_by_changes(&base, &server, &client, &repaired));
    PURR_CHECK(!purr_entity_alive(&repaired.entities, repaired.Control.root));
    PURR_CHECK(purr_map_count(repaired.purr_visibility_state.anchors) == 2);
    // The first child detached: only its links and its anchor change, no record of any entity
    purr_world_free(&client);
    purr_world_copy(&client, &repaired);
    purr_world_free(&base);
    purr_world_copy(&base, &server);
    server.Placement.detachFirst = true;
    purr_world_tick(&server);
    purr_world_free(&repaired);
    PURR_CHECK(repaired_by_changes(&base, &server, &client, &repaired));
    PURR_CHECK(purr_map_count(repaired.purr_visibility_state.anchors) == 1);
    // ...and the hidden root moved: the child still under it keeps its record and gets another anchor
    purr_world_free(&client);
    purr_world_copy(&client, &repaired);
    purr_world_free(&base);
    purr_world_copy(&base, &server);
    Transform root = purr_get_Transform(&server, server.Control.root);
    root.localPosition = purr_f3(40, -3, 9);
    purr_set_Transform(&server, server.Control.root, root);
    purr_world_tick(&server);
    PURR_CHECK(purr_game_api.client_hash(&client, purr_player_from_index(0)) != purr_game_api.client_hash(&server, purr_player_from_index(0)));
    purr_world_free(&repaired);
    PURR_CHECK(repaired_by_changes(&base, &server, &client, &repaired)); // The anchor as the whole projection has it
    PURR_CHECK(purr_map_count(repaired.purr_visibility_state.anchors) == 1);
    purr_world_free(&repaired);
    purr_world_free(&client);
    purr_world_free(&base);
    purr_world_free(&server);
}

PURR_TEST(visibility_projection_omits_boundary_placement_when_leaf_transform_is_hidden)
{
    purr_world server = {0}, client = {0};
    purr_world_init(&server, 0.1f);
    server.Placement.hideRoot = true;
    server.Placement.hideFirstTransform = true;
    purr_world_tick(&server);
    uint32_t size;
    uint8_t *bytes = project(&server, 0, &size);
    PURR_REQUIRE(purr_game_api.load_client_state(&client, bytes, size));
    PURR_CHECK(purr_entity_alive(&client.entities, client.Control.first));
    PURR_CHECK(!purr_has_Transform(&client, client.Control.first));
    PURR_CHECK(purr_map_count(client.purr_visibility_state.anchors) == 1);
    free(bytes);
    purr_world_free(&client);
    purr_world_free(&server);
}

PURR_TEST(visibility_projection_discloses_only_recipients_command_sequence_metadata)
{
    purr_world server = {0}, client = {0};
    purr_world_init(&server, 0.1f);
    purr_world_tick(&server);
    server.purr_command_state.seq0 = 137;
    server.purr_command_state.seq1 = 149;
    server.purr_command_state.seq2 = 163;
    uint32_t size;
    uint8_t *bytes = project(&server, 1, &size);
    PURR_REQUIRE(purr_game_api.load_client_state(&client, bytes, size));
    PURR_CHECK(client.purr_command_state.seq0 == 0 && client.purr_command_state.seq1 == 149 && client.purr_command_state.seq2 == 0);
    const uint64_t hash = purr_game_api.client_hash(&server, purr_player_from_index(1));
    server.purr_command_state.seq0++;
    server.purr_command_state.seq2++;
    PURR_CHECK(purr_game_api.client_hash(&server, purr_player_from_index(1)) == hash);
    PURR_CHECK(purr_game_api.client_hash(&client, purr_player_from_index(1)) == hash);
    free(bytes);
    purr_world_free(&client);
    purr_world_free(&server);
}

PURR_TEST(visibility_projection_journals_permitted_destruction_without_local_listeners)
{
    purr_world server = {0};
    purr_event_log events[PURR_GAME_PLAYERS] = {{0}};
    purr_world_init(&server, 0.1f);
    purr_world_tick(&server);
    const purr_entity root = server.Control.root, middle = server.Control.middle;
    server.Control.destroyRoot = true;
    PURR_REQUIRE(purr_game_api.tick_client_events && purr_game_api.check_client_events);
    purr_game_api.tick_client_events(&server, NULL, events, NULL);
    for (uint32_t player = 0; player < PURR_GAME_PLAYERS; player++) {
        uint32_t at = 0, root_causes = 0, hidden_causes = 0;
        for (const purr_heard *h; (h = purr_event_log_next(&events[player], &at));) {
            if (h->event != PURR_HEARD_DESTROYED_CAUSE) continue;
            if (purr_entity_equal(h->target, root)) root_causes++;
            if (purr_entity_equal(h->target, middle)) hidden_causes++;
        }
        PURR_CHECK(root_causes == 1);
        PURR_CHECK(hidden_causes == (player == 1 ? 1u : 0u));
        PURR_CHECK(purr_game_api.check_client_events(events[player].bytes, events[player].size, NULL, NULL));
        purr_event_log_free(&events[player]);
    }
    purr_world_free(&server);
}

enum { PROJECTION_HISTORY = 512 };

typedef struct projection_network {
    purr_loopback *net;
    purr_server *server;
    purr_client *clients[2];
    purr_world *history;
    uint32_t history_ticks[PROJECTION_HISTORY];
    int phases[2];
    double now;
} projection_network;

static void sample_projection(void *user, uint32_t tick, void *input)
{
    (void)tick;
    *(Controls *)input = (Controls){.phase = *(const int *)user};
}

static void step_projection(projection_network *f)
{
    f->now += 1.0 / 120.0;
    purr_loopback_set_time(f->net, f->now);
    for (unsigned i = 0; i < 2; i++) if (f->clients[i]) purr_client_update(f->clients[i], f->now);
    purr_server_update(f->server, f->now);
    const uint32_t tick = purr_server_tick(f->server), index = tick % PROJECTION_HISTORY;
    if (f->history_ticks[index] != tick) {
        purr_world_copy(&f->history[index], purr_server_world(f->server));
        f->history_ticks[index] = tick;
    }
}

static bool projection_matches(const projection_network *f, unsigned client)
{
    const purr_client_status status = purr_client_status_of(f->clients[client]);
    const purr_world *verified = purr_client_verified_world(f->clients[client]);
    if (!verified || status.state != PURR_SESSION_CONNECTED || f->history_ticks[status.verified_tick % PROJECTION_HISTORY] != status.verified_tick) return false;
    const purr_world *authoritative = &f->history[status.verified_tick % PROJECTION_HISTORY];
    return purr_game_api.client_hash(verified, status.player) == purr_game_api.client_hash(authoritative, status.player);
}

static bool projection_stage(const projection_network *f, int phase)
{
    for (unsigned i = 0; i < 2; i++) {
        const purr_client_status status = purr_client_status_of(f->clients[i]);
        const purr_world *verified = purr_client_verified_world(f->clients[i]);
        if (!verified || status.state != PURR_SESSION_CONNECTED || verified->Control.phase != phase) return false;
        const bool private_owner = phase == 1 ? i == 1 : i == 0;
        if (purr_entity_alive(&verified->entities, verified->Control.chunk) != private_owner
            || purr_has_Secret(verified, verified->Control.card) != private_owner
            || purr_entity_alive(&verified->entities, verified->Control.player) == private_owner) return false;
        if (phase == 3 && purr_get_Health(verified, verified->Control.card).value > 980) return false;
        if (!projection_matches(f, i)) return false;
    }
    return true;
}

PURR_TEST(visibility_generated_sessions_stream_reveals_concealments_and_hidden_impacts_under_loss)
{
    projection_network f = {0};
    memset(f.history_ticks, 0xff, sizeof f.history_ticks);
    f.history = calloc(PROJECTION_HISTORY, sizeof *f.history);
    PURR_REQUIRE(f.history != NULL);
    f.net = purr_loopback_create(0x7669736962696c69ULL);
    purr_loopback_set_conditions(f.net, (purr_net_conditions){.latency = 0.03, .jitter = 0.01, .loss = 0.1});
    f.server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 20,
        .transports = {purr_loopback_endpoint(f.net, 1)}, .wait_for_first = true}, f.now);
    f.clients[0] = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
        .transport = purr_loopback_endpoint(f.net, 2), .server = purr_loopback_address(1),
        .sample = sample_projection, .user = &f.phases[0], .lead = 2}, f.now);
    for (unsigned i = 0; i < 1800 && purr_client_status_of(f.clients[0]).state != PURR_SESSION_CONNECTED; i++) step_projection(&f);
    PURR_REQUIRE(purr_client_status_of(f.clients[0]).state == PURR_SESSION_CONNECTED);
    PURR_REQUIRE(purr_client_status_of(f.clients[0]).player.id == 1);
    f.clients[1] = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
        .transport = purr_loopback_endpoint(f.net, 3), .server = purr_loopback_address(1),
        .sample = sample_projection, .user = &f.phases[1], .lead = 2}, f.now);
    for (unsigned i = 0; i < 1800 && !projection_stage(&f, 0); i++) step_projection(&f);
    PURR_CHECK(projection_stage(&f, 0));
    PURR_CHECK(purr_client_status_of(f.clients[1]).player.id == 2);
    for (int phase = 1; phase <= 3; phase++) {
        f.phases[0] = phase;
        for (unsigned i = 0; i < 1200 && !projection_stage(&f, phase); i++) step_projection(&f);
        PURR_CHECK(projection_stage(&f, phase));
    }
    const uint32_t verified = purr_client_status_of(f.clients[1]).verified_tick;
    for (unsigned i = 0; i < 240; i++) step_projection(&f);
    PURR_CHECK(purr_client_status_of(f.clients[1]).verified_tick >= verified + 20);
    PURR_CHECK(projection_matches(&f, 0));
    PURR_CHECK(projection_matches(&f, 1));
    purr_client_destroy(f.clients[1]);
    purr_client_destroy(f.clients[0]);
    purr_server_destroy(f.server);
    purr_loopback_destroy(f.net);
    for (unsigned i = 0; i < PROJECTION_HISTORY; i++) purr_world_free(&f.history[i]);
    free(f.history);
}
