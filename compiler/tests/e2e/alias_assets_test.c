#include <stdlib.h>
#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

extern const uint8_t purr_game_pack[];
extern const size_t purr_game_pack_size;

PURR_TEST(alias_assets_keep_mesh_shapes_borrows_and_checked_references)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world world = {0}, copy = {0}, decoded = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Probe.vertices == 4);
    PURR_CHECK(world.Probe.listCount == 2);
    PURR_CHECK(world.Probe.mapCount == 4);
    PURR_CHECK(world.Probe.referenced == 12);
    PURR_CHECK(world.Probe.qualifiedIndices == 9);
    PURR_CHECK(world.Probe.listVertices == 6);
    PURR_CHECK(world.Probe.mapIndices == 6);
    PURR_CHECK(world.Probe.oneListCount == 1);
    PURR_CHECK(world.Probe.oneMapCount == 1);
    PURR_CHECK(world.Probe.forwarded == 6);
    PURR_CHECK(world.Probe.empty == 0);

    const uint64_t hash = purr_world_hash(&world);
    purr_world_copy(&copy, &world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    void *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&decoded, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&decoded) == hash);
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_tick(&copy);
    purr_world_tick(&decoded);
    PURR_CHECK(copy.Probe.referenced == 12);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&decoded));
    PURR_CHECK(purr_world_hash(&world) == hash);
    purr_world_free(&decoded);
    purr_world_free(&copy);
    purr_world_free(&world);
    purr_pack_unload();
}
