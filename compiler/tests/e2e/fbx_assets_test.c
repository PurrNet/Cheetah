#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world world, copy;

// What the view read at the last frame (fbx_assets.purr's Show): whether the triangle and the rig had their three
// corners and indices each, and where the match's pose had the hand, by itself and in the model.
static int saw_frames;
static bool saw_whole;
static float saw_hand, saw_hand_in_model;

void SawFbx(const int32_t triangle_corners, const int32_t triangle_indices, const int32_t rig_corners, const int32_t rig_indices,
            const float hand, const float hand_in_model)
{
    saw_frames++;
    saw_whole = triangle_corners == 3 && triangle_indices == 3 && rig_corners == 3 && rig_indices == 3;
    saw_hand = hand;
    saw_hand_in_model = hand_in_model;
}

static bool same(const purr_world *a, const purr_world *b)
{
    const uint32_t size = purr_world_pack(a, NULL, 0);
    if (purr_world_pack(b, NULL, 0) != size) return false;
    uint8_t *x = malloc(size), *y = malloc(size);
    purr_world_pack(a, x, size);
    purr_world_pack(b, y, size);
    const bool equal = memcmp(x, y, size) == 0 && purr_world_hash(a) == purr_world_hash(b);
    free(x);
    free(y);
    return equal;
}

static bool start(void)
{
    if (!purr_assets_load(purr_game_pack, purr_game_pack_size)) return false;
    purr_world_init(&world, 0.25f);
    purr_world_tick(&world);
    if (world.FbxProbe.firstFailure) printf("    FBX check %d of %d failed\n", world.FbxProbe.firstFailure, world.FbxProbe.checks);
    return true;
}

PURR_TEST(fbx_assets_static_skinned_collections_contracts_and_match_sampling)
{
    PURR_REQUIRE(start());
    const FbxProbe *p = &world.FbxProbe;
    PURR_CHECK(p->checks == 28 && p->passed == p->checks);
    PURR_CHECK(p->position == -2 && p->modelPosition == -4);
    PURR_CHECK(purr_list_read_count(&world.heap, p->geometry) == 3);
    PURR_CHECK(purr_list_read_count(&world.heap, p->indices) == 3);
    const purr_bone_transform *rest = purr_list_read(&world.heap, p->rest.transforms, p->hand.index, sizeof *rest);
    PURR_REQUIRE(rest);
    PURR_CHECK(rest->position.x == -1);
    purr_local local = {0};
    purr_local_init(&local);
    purr_views views = {0};
    saw_frames = 0;
    purr_frame(&world, NULL, 1, NULL, NULL, 1.0f, &local, &views);
    // A view reads the static triangle and the rig whole, and the match's pose where the tick left it.
    PURR_CHECK(saw_frames == 1 && saw_whole);
    PURR_CHECK(saw_hand == p->position && saw_hand_in_model == p->modelPosition);
    purr_local_free(&local);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&world);
    purr_pack_unload();
}

PURR_TEST(fbx_poses_survive_snapshots_serialization_and_repeated_sampling)
{
    PURR_REQUIRE(start());
    purr_world_copy(&copy, &world);
    const uint64_t old_hash = purr_world_hash(&copy);
    purr_world_tick(&world);
    PURR_CHECK(world.FbxProbe.position == -3 && copy.FbxProbe.position == -2);
    PURR_CHECK(purr_world_hash(&copy) == old_hash);
    purr_world_tick(&copy);
    PURR_CHECK(same(&world, &copy));
    purr_world_free(&copy);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    purr_world_pack(&world, bytes, size);
    memset(&copy, 0, sizeof copy);
    PURR_REQUIRE(purr_world_unpack(&copy, bytes, size));
    free(bytes);
    PURR_CHECK(same(&world, &copy));
    for (int i = 0; i < 20; i++) {
        purr_world_tick(&world);
        purr_world_tick(&copy);
    }
    PURR_CHECK(same(&world, &copy));
    printf("    FBX match hash: %llu\n", (unsigned long long)purr_world_hash(&world));
    PURR_CHECK(purr_world_hash(&world) == FBX_HASH);
    const uint64_t used = purr_heaps_used(&world.heap);
    for (int i = 0; i < 100; i++) purr_world_tick(&world);
    PURR_CHECK(purr_heaps_used(&world.heap) == used);
    purr_world_free(&copy);
    purr_world_free(&world);
    purr_pack_unload();
}
