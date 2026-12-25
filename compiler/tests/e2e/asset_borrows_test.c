#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;
static purr_world world, kept;
static purr_local local;
static purr_views views;

int32_t ScratchMark(void) { return (int32_t)purr_scratch_mark(); }

PURR_TEST(mesh_asset_collections_are_lent_to_helpers_without_retaining_the_pack)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    for (int frame = 1; frame <= 3; frame++) {
        if (frame == 2) PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
        purr_world_copy(&kept, &world);
        const uint64_t before = purr_world_hash(&kept);
        purr_world_tick(&world);
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        PURR_CHECK(world.Geometry.count == 2 && world.Geometry.vertices > 0);
        PURR_CHECK(local.Seen.models == 4 && local.Seen.shapes == 8 && local.Seen.entries == 6);
        PURR_CHECK(local.Seen.vertices == world.Geometry.vertices && local.Seen.misses == frame);
        PURR_CHECK(local.Seen.order == frame && local.Seen.found && local.Seen.kept.id > 0 && local.Seen.outline.id > 0);
        // Passed beside an effectful argument and a list of ints the helper adds to, which a mesh's indices are: the
        // pack's list and its map are handed over as they are, with no copy of them in the scratch area on the way in
        PURR_CHECK(local.Seen.before == local.Seen.inside && local.Seen.before == local.Seen.named);
        PURR_CHECK(purr_list_read_count(&local.heap, local.Seen.values) == 2 * frame);
        // And to a function that takes an Action, whose code is written out where it's called: -1 says a copy was made
        PURR_CHECK(local.Seen.action == 2 && local.Seen.namedAction == 1);
        // The pair a helper picked, the quad a method did, and the strip a map had: each read after its helper returned
        PURR_CHECK(local.Seen.picked == 6 && local.Seen.keptVertices == 4 && local.Seen.outlineFaces == 6);
        PURR_CHECK(purr_world_hash(&kept) == before);
        PURR_CHECK(purr_scratch_mark() == 0);
    }
    purr_local_free(&local);
    purr_world_free(&world);
    purr_world_free(&kept);
    purr_pack_unload();
}
