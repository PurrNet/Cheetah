#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"
extern const uint8_t purr_game_pack[];
extern const size_t purr_game_pack_size;

static void equality(const purr_world *w)
{
    PURR_CHECK(w->Probe.equal && w->Probe.different && w->Probe.defaults);
    PURR_CHECK(w->Probe.sameGeometryDifferentNames);
    PURR_CHECK(w->Probe.beforeEffect && w->Probe.afterEffect);
    PURR_CHECK(w->Probe.orderedEqual && w->Probe.orderedDifferent);
    PURR_CHECK(w->Probe.order == 1234 && w->Probe.calls == 4);
    PURR_CHECK(w->Probe.folded == 9);
}

PURR_TEST(asset_reference_prefab_snapshot_pack_and_reload)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world w = {0}, copy = {0}, decoded = {0};
    purr_world_init(&w, .1f);
    purr_world_tick(&w);
    equality(&w);
    PURR_CHECK(w.Probe.count == 6);
    PURR_CHECK(w.Probe.empty == 0);
    const uint64_t hash = purr_world_hash(&w);
    purr_world_copy(&copy, &w);
    const uint32_t size = purr_world_pack(&w, NULL, 0);
    void *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    PURR_REQUIRE(purr_world_pack(&w, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&decoded, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&decoded) == hash);
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_tick(&copy);
    purr_world_tick(&decoded);
    equality(&copy);
    equality(&decoded);
    PURR_CHECK(copy.Probe.count == 6);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&decoded));
    decoded.Probe.held.id = INT64_MAX; // Arbitrary received/trusted-C identity is safe and reads empty.
    purr_world_tick(&decoded);
    PURR_CHECK(decoded.Probe.heldCount == 0);
    purr_local local = {0}; purr_views views = {0};
    purr_local_init(&local);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.LocalProbe.count == 6);
    PURR_CHECK(purr_world_hash(&w) == hash);
    purr_local_free(&local);
    purr_world_free(&w); purr_world_free(&copy); purr_world_free(&decoded);
}

PURR_TEST(asset_reference_equality_preserves_unknown_received_identity_and_geometry_reload)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world world = {0}, decoded = {0};
    purr_world_init(&world, 0.1f);
    world.Probe.left.id = world.Probe.right.id = INT64_MAX;
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    void *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&decoded, bytes, size));
    free(bytes);
    purr_world_tick(&decoded);
    equality(&decoded);
    PURR_CHECK(decoded.Probe.receivedEqual); // Unknown nonzero IDs compare as IDs, not empty resolved meshes.
    decoded.Probe.right.id = 0;
    purr_world_tick(&decoded);
    PURR_CHECK(!decoded.Probe.receivedEqual);
    decoded.Probe.right.id = INT64_MAX - 1;
    purr_world_tick(&decoded);
    PURR_CHECK(!decoded.Probe.receivedEqual);

    const purr_pack_entry *entry = purr_pack_find("box", PURR_PACK_MESH);
    PURR_REQUIRE(entry != NULL);
    const uint64_t offset = entry->offset;
    uint8_t *changed = malloc(purr_game_pack_size);
    PURR_REQUIRE(changed != NULL);
    memcpy(changed, purr_game_pack, purr_game_pack_size);
    purr_pack_header header;
    memcpy(&header, changed, sizeof header);
    const size_t at = (size_t)header.region_at + offset + sizeof(purr_block);
    PURR_REQUIRE(at + sizeof(float) <= purr_game_pack_size);
    float x;
    memcpy(&x, changed + at, sizeof x);
    x += 0.25f;
    memcpy(changed + at, &x, sizeof x);
    const float before = decoded.Probe.firstX;
    PURR_REQUIRE(purr_assets_load(changed, purr_game_pack_size));
    free(changed);
    purr_world_tick(&decoded);
    equality(&decoded);
    PURR_CHECK(decoded.Probe.firstX == x && decoded.Probe.firstX != before);
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_free(&decoded);
    purr_world_free(&world);
}
