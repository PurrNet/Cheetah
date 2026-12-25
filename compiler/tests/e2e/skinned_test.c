#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "game.h"
#include "purr/pack.h"
#include "purr/skinned_data.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world world;
static purr_world copy;

static void start(void)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 0.25f);
    purr_world_tick(&world);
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

static float position(const purr_world *w, const bool original)
{
    const purr_list transforms = original ? w->Probe.original.transforms : w->Probe.pose.transforms;
    const purr_bone_transform *at = purr_list_read(&w->heap, transforms, w->Probe.hand.index, sizeof *at);
    return at ? at->position.x : 12345.0f;
}

PURR_TEST(skinned_checked_catalogs_contracts_sampling_and_decode)
{
    start();
    const Probe *p = &world.Probe;
    if (p->firstFailure) printf("    check %d of %d failed\n", p->firstFailure, p->checks);
    PURR_CHECK(p->checks == 44 && p->passed == p->checks);
    PURR_CHECK(p->position == -6.0f && position(&world, false) == -6.0f);
    PURR_CHECK(position(&world, true) == 0.0f);
    PURR_CHECK(purr_list_read_count(&world.heap, p->model.vertices) == 4);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&world);
    purr_pack_unload();
}

PURR_TEST(skinned_persistent_values_snapshots_and_serialization)
{
    start();
    purr_world_copy(&copy, &world);
    const uint64_t old_hash = purr_world_hash(&copy);
    purr_world_tick(&world);
    PURR_CHECK(position(&world, false) == -12.0f && position(&copy, false) == -6.0f);
    PURR_CHECK(purr_world_hash(&copy) == old_hash);
    purr_world_tick(&copy);
    PURR_CHECK(same(&world, &copy));
    for (int i = 0; i < 11; i++) {
        purr_world_tick(&world);
        purr_world_tick(&copy);
    }
    PURR_CHECK(same(&world, &copy));
    purr_world_free(&copy);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    purr_world_pack(&world, bytes, size);
    memset(&copy, 0, sizeof copy);
    PURR_REQUIRE(purr_world_unpack(&copy, bytes, size));
    free(bytes);
    PURR_CHECK(same(&world, &copy));
    purr_world_tick(&world);
    purr_world_tick(&copy);
    PURR_CHECK(same(&world, &copy) && position(&world, true) == 0.0f);
    printf("    hash: %llu\n", (unsigned long long)purr_world_hash(&world));
    PURR_CHECK(purr_world_hash(&world) == SKINNED_HASH);
    purr_world_free(&copy);
    purr_world_free(&world);
    purr_pack_unload();
}

PURR_TEST(skinned_persistent_pose_sampling_reuses_storage)
{
    start();
    for (int i = 0; i < 60; i++) purr_world_tick(&world);
    const uint64_t used = purr_heaps_used(&world.heap);
    for (int i = 0; i < 100; i++) purr_world_tick(&world);
    PURR_CHECK(purr_heaps_used(&world.heap) == used && world.Probe.passed == world.Probe.checks);
    purr_world_free(&world);
    purr_pack_unload();
}

static uint32_t little_word(const uint8_t *at)
{
    return (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24;
}

PURR_TEST(skinned_assets_reject_changed_valid_content_without_replacing_the_pack)
{
    start();
    const purr_pack_entry *before = purr_pack_find("hero", PURR_PACK_SKINNED);
    PURR_REQUIRE(before != NULL);
    const uint64_t hash = purr_world_hash(&world);
    uint8_t *clone = malloc(purr_game_pack_size);
    memcpy(clone, purr_game_pack, purr_game_pack_size);
    size_t model = 0;
    for (; model + PURR_SKINNED_HEADER_SIZE <= purr_game_pack_size; model++) {
        if (memcmp(clone + model, "TSKN", 4) == 0) break;
    }
    PURR_REQUIRE(model + PURR_SKINNED_HEADER_SIZE <= purr_game_pack_size);
    const uint32_t size = little_word(clone + model + 8), vertex = little_word(clone + model + 36);
    PURR_REQUIRE(size <= purr_game_pack_size - model && vertex <= size - sizeof(float));
    // A finite vertex change preserves structural validity and skeleton identity.
    clone[model + vertex] = 0;
    clone[model + vertex + 1] = 0;
    clone[model + vertex + 2] = 128;
    clone[model + vertex + 3] = 63;
    PURR_REQUIRE(purr_skinned_data_validate(clone + model, size));
    PURR_CHECK(!purr_assets_load(clone, purr_game_pack_size));
    PURR_CHECK(purr_pack_find("hero", PURR_PACK_SKINNED) == before && purr_world_hash(&world) == hash);
    purr_world_tick(&world);
    PURR_CHECK(world.Probe.position == -12.0f && world.Probe.passed == world.Probe.checks);
    memcpy(clone, purr_game_pack, purr_game_pack_size);
    PURR_CHECK(purr_assets_load(clone, purr_game_pack_size));
    free(clone);
    purr_world_tick(&world);
    PURR_CHECK(world.Probe.position == -18.0f);
    purr_world_free(&world);
    purr_pack_unload();
}
