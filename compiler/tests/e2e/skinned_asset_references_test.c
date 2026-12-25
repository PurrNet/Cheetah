#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static void checked(const purr_world *world)
{
    PURR_CHECK(world->Probe.count == 6 && world->Probe.emptyCount == 0);
    PURR_CHECK(world->Probe.equal && world->Probe.differentNames && world->Probe.defaults);
    PURR_CHECK(world->Probe.beforeEffect && world->Probe.ordered);
    PURR_CHECK(world->Probe.order == 12 && world->Probe.calls == 2);
    PURR_CHECK(world->Probe.folded.at[0] == 0 && sizeof world->Probe.folded.at / sizeof world->Probe.folded.at[0] == 2);
}

// What the view handed over at the last frame (skinned_asset_references.purr's Show): how many models it read
// through a reference, and for each whether its lists were the loaded pack's own, whole and where the pack has them.
#define READS 3

static uint32_t saw_reads;
static bool saw_borrowed[READS];

void SawModel(const int32_t which, const purr_vertex3 *vertices, const int32_t vertex_count, const int32_t *indices,
              const int32_t index_count)
{
    saw_reads++;
    if (which < 0 || which >= READS) return;
    const purr_pack_entry *e = purr_pack_find(which == 2 ? "detailed" : "first", PURR_PACK_SKINNED);
    if (!e) return;
    const purr_skinned_lists packed = purr_pack_skinned_of(e, sizeof *vertices);
    saw_borrowed[which] = vertex_count > 0 && vertex_count == purr_list_count(packed.vertices) && index_count > 0
        && index_count == purr_list_count(packed.indices) && vertices == purr_list_at(packed.vertices, 0, sizeof *vertices)
        && indices == purr_list_at(packed.indices, 0, sizeof *indices);
}

static void frame(purr_world *world, purr_local *local, purr_views *views)
{
    saw_reads = 0;
    memset(saw_borrowed, 0, sizeof saw_borrowed);
    purr_frame(world, NULL, 1, NULL, NULL, 1, local, views);
}

static void borrowed_paths(void)
{
    // A component-owned model would be a copy, away from the pack's lists and so from its levels of detail,
    // which are found by the index list. The reference resolver must preserve both original borrows.
    PURR_CHECK(saw_reads == READS && saw_borrowed[0] && saw_borrowed[1] && saw_borrowed[2]);
    const purr_pack_entry *small = purr_pack_find("first", PURR_PACK_SKINNED);
    const purr_pack_entry *detailed = purr_pack_find("detailed", PURR_PACK_SKINNED);
    PURR_REQUIRE(small != NULL && detailed != NULL);
    purr_mesh_levels levels;
    PURR_CHECK(!purr_pack_list_levels(purr_pack_skinned_of(small, sizeof(purr_vertex3)).indices, &levels));
    PURR_CHECK(purr_pack_list_levels(purr_pack_skinned_of(detailed, sizeof(purr_vertex3)).indices, &levels) && levels.count > 0u);
}

PURR_TEST(skinned_asset_references_keep_identity_snapshots_and_current_pack_borrows)
{
    // A known declaration can exist before a pack is loaded. Value is empty,
    // while the stored identity remains available for equality/serialization.
    purr_world unloaded = {0};
    purr_world_init(&unloaded, 0.1f);
    purr_world_tick(&unloaded);
    PURR_CHECK(unloaded.Probe.heldCount == 0 && unloaded.Probe.clips == 0 && unloaded.Probe.bones == 0);
    PURR_CHECK(unloaded.Probe.equal && unloaded.Probe.differentNames);
    purr_world_free(&unloaded);
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world world = {0}, copy = {0}, decoded = {0};
    purr_local local = {0};
    purr_views views = {0};
    purr_world_init(&world, 0.1f);
    purr_world_tick(&world);
    checked(&world);
    PURR_CHECK(world.Probe.heldCount == 6 && world.Probe.clips == 2 && world.Probe.bones > 0);
    const int64_t identity = world.Probe.held.id;
    const uint64_t hash = purr_world_hash(&world);
    purr_world_copy(&copy, &world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    void *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL && purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&decoded, bytes, size));
    free(bytes);
    PURR_CHECK(decoded.Probe.held.id == identity && purr_world_hash(&decoded) == hash);
    purr_local_init(&local);
    frame(&world, &local, &views);
    borrowed_paths();
    // Local Spawn is deferred until the current view finishes. The new
    // entity's asset reference is readable on the following frame.
    PURR_CHECK(local.LocalProbe.count == 0 && purr_world_hash(&world) == hash);
    frame(&world, &local, &views);
    borrowed_paths();
    PURR_CHECK(local.LocalProbe.count == 6 && purr_world_hash(&world) == hash);

    const purr_skinned_lists before = purr_pack_skinned_of(purr_pack_find("first", PURR_PACK_SKINNED), sizeof(purr_vertex3));
    uint64_t old_proof, new_proof;
    PURR_REQUIRE(purr_pack_skinned_proof(before.data, &old_proof, NULL));
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    const purr_skinned_lists after = purr_pack_skinned_of(purr_pack_find("first", PURR_PACK_SKINNED), sizeof(purr_vertex3));
    PURR_REQUIRE(purr_pack_skinned_proof(after.data, &new_proof, NULL));
    PURR_CHECK(old_proof != new_proof && world.Probe.held.id == identity);
    frame(&world, &local, &views);
    borrowed_paths();
    PURR_CHECK(purr_world_hash(&world) == hash);

    // Existing skinned compatibility rejects a changed candidate before the
    // current globals/proofs are replaced. References retain that contract.
    unsigned char *changed = malloc(purr_game_pack_size);
    PURR_REQUIRE(changed != NULL);
    memcpy(changed, purr_game_pack, purr_game_pack_size);
    purr_pack_header header;
    memcpy(&header, changed, sizeof header);
    const size_t vertex_at = (size_t)header.region_at
        + purr_handle_offset(after.vertices.at) - PURR_PACK_BASE + sizeof(purr_block);
    PURR_REQUIRE(vertex_at + sizeof(float) <= purr_game_pack_size);
    const float replacement = 123;
    memcpy(changed + vertex_at, &replacement, sizeof replacement);
    PURR_CHECK(!purr_assets_load(changed, purr_game_pack_size));
    // Missing model entries retain the existing skinned compatibility rule:
    // reject the candidate atomically instead of replacing current globals.
    memcpy(changed, purr_game_pack, purr_game_pack_size);
    purr_pack_header *missing = (purr_pack_header *)(void *)changed;
    missing->entries = 0;
    PURR_CHECK(!purr_assets_load(changed, purr_game_pack_size));
    free(changed);
    uint64_t retained_proof;
    PURR_REQUIRE(purr_pack_skinned_proof(after.data, &retained_proof, NULL));
    PURR_CHECK(retained_proof == new_proof);
    frame(&world, &local, &views);
    borrowed_paths();

    const int64_t rest_identity = decoded.Probe.left.id;
    decoded.Probe.held.id = rest_identity;
    decoded.Probe.left.id = decoded.Probe.right.id = INT64_MAX;
    purr_world_tick(&decoded);
    PURR_CHECK(decoded.Probe.heldCount == 6 && decoded.Probe.clips == 0);
    PURR_CHECK(decoded.Probe.receivedEqual); // Unknown IDs compare before resolution.

    decoded.Probe.held.id = INT64_MAX;
    purr_world_tick(&decoded);
    checked(&decoded);
    PURR_CHECK(decoded.Probe.heldCount == 0 && decoded.Probe.clips == 0 && decoded.Probe.bones == 0);
    copy.Probe.held.id = identity;
    purr_world_tick(&copy);
    checked(&copy);
    PURR_CHECK(copy.Probe.heldCount == 6);

    // The pack goes: the reference's identity and the match stay as they were.
    frame(&world, &local, &views);
    borrowed_paths();
    PURR_CHECK(purr_world_hash(&world) == hash);
    purr_pack_unload();
    PURR_CHECK(purr_pack_find("first", PURR_PACK_SKINNED) == NULL);
    uint64_t absent_proof = UINT64_MAX;
    PURR_CHECK(!purr_pack_skinned_proof(after.data, &absent_proof, NULL) && absent_proof == UINT64_MAX);
    PURR_CHECK(world.Probe.held.id == identity && purr_world_hash(&world) == hash);

    // Asset Value retains the named global's borrowed lifetime, just like
    // static Asset. Do not assert indices.count == 0 or dereference stale
    // typed lists. Checked catalog operations reject the absent model.
    local.LocalProbe.borrowLifetime = true;
    frame(&world, &local, &views);
    PURR_CHECK(local.LocalProbe.sameIdentity && local.LocalProbe.distinctName);
    PURR_CHECK(local.LocalProbe.resolvedClips == 0 && local.LocalProbe.namedClips == 0);
    PURR_CHECK(local.LocalProbe.resolvedBones == 0 && local.LocalProbe.namedBones == 0);
    PURR_CHECK(saw_reads == 0 && world.Probe.held.id == identity && purr_world_hash(&world) == hash);

    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    const purr_skinned_lists reloaded = purr_pack_skinned_of(purr_pack_find("first", PURR_PACK_SKINNED), sizeof(purr_vertex3));
    uint64_t reloaded_proof;
    PURR_REQUIRE(purr_pack_skinned_proof(reloaded.data, &reloaded_proof, NULL));
    PURR_CHECK(reloaded_proof != new_proof && world.Probe.held.id == identity);
    frame(&world, &local, &views);
    PURR_CHECK(local.LocalProbe.sameIdentity && local.LocalProbe.distinctName);
    PURR_CHECK(local.LocalProbe.resolvedClips == 2 && local.LocalProbe.namedClips == 2);
    PURR_CHECK(local.LocalProbe.resolvedBones > 0 && local.LocalProbe.resolvedBones == local.LocalProbe.namedBones);
    PURR_CHECK(purr_world_hash(&world) == hash);
    local.LocalProbe.borrowLifetime = false;
    frame(&world, &local, &views);
    borrowed_paths();
    PURR_CHECK(local.LocalProbe.count == 6 && purr_world_hash(&world) == hash);

    purr_local_free(&local);
    purr_world_free(&world);
    purr_world_free(&copy);
    purr_world_free(&decoded);
    purr_pack_unload();
}
