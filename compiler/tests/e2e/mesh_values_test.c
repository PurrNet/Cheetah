#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"
extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;
_Static_assert(sizeof(((Saved *)0)->single) == 24, "a mesh value is an ID and the two lists of a mesh the game made");
_Static_assert(sizeof(((Saved *)0)->pair) == 48, "arrays contain the values");
PURR_TEST(mesh_collections_keep_ids_across_snapshots_packing_and_reload)
{
    purr_world world = {0}, snapshot = {0}, restored = {0};
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, .1f);
    purr_world_tick(&world);
    PURR_CHECK(world.Saved.count == 45 && world.Saved.copied == 0);
    purr_world_copy(&snapshot, &world);
    const uint64_t hash = purr_world_hash(&snapshot);
    const int first = world.Saved.firstCount;
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    // A replacement pack can enumerate a glob differently. Retained element IDs
    // must keep selecting the same file, rather than its old physical slot.
    const purr_pack_entry *geometry = purr_pack_find("models", PURR_PACK_MESH_LIST);
    const purr_pack_entry *ids = purr_pack_find("models#mesh-values", PURR_PACK_LIST);
    PURR_REQUIRE(geometry && ids && geometry->size == 2 && ids->size == 2);
    uint8_t *replacement = malloc(purr_game_pack_size);
    PURR_REQUIRE(replacement != NULL);
    memcpy(replacement, purr_game_pack, purr_game_pack_size);
    purr_pack_header header;
    memcpy(&header, replacement, sizeof header);
    const uint64_t offsets[] = {geometry->offset, ids->offset};
    // Their two elements swapped: a mesh's two lists, and a Mesh<V> value (an ID, and no lists)
    const size_t element[] = {sizeof(purr_mesh_lists), sizeof(int64_t) + 2u * sizeof(purr_list)};
    for (unsigned i = 0; i < 2; i++) {
        const size_t at = (size_t)header.region_at + offsets[i] + sizeof(purr_block);
        PURR_REQUIRE(at + 2u * element[i] <= purr_game_pack_size);
        uint8_t held[sizeof(int64_t) + 2u * sizeof(purr_list)];
        memcpy(held, replacement + at, element[i]);
        memcpy(replacement + at, replacement + at + element[i], element[i]);
        memcpy(replacement + at + element[i], held, element[i]);
    }
    PURR_REQUIRE(purr_assets_load(replacement, purr_game_pack_size));
    free(replacement);
    PURR_REQUIRE(purr_world_unpack(&restored, bytes, size));
    free(bytes);
    purr_world_tick(&world);
    purr_world_tick(&restored);
    PURR_CHECK(world.Saved.count == 45 && restored.Saved.count == 45);
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&restored));
    PURR_CHECK(world.Saved.asyncCount == 9);
    PURR_CHECK(world.Saved.firstCount == first && restored.Saved.firstCount == first);
    PURR_CHECK(purr_world_hash(&snapshot) == hash);
    world.Saved.single.id = INT64_MAX;
    purr_world_tick(&world);
    PURR_CHECK(world.Saved.count == 36); // Unknown received IDs resolve to empty geometry.
    purr_world_free(&snapshot);
    purr_world_free(&restored);
    purr_world_free(&world);
    purr_pack_unload();
}
