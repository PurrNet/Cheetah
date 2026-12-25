#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/pack.h"
#include "purr/skinned_data.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world world, copy;

static void start(void)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 0.25f);
    purr_world_tick(&world);
}

static float position(const purr_world *w)
{
    const purr_bone_transform *at = purr_list_read(&w->heap, w->Probe.pose.transforms, 1, sizeof *at);
    return at ? at->position.x : 12345.0f;
}

static float fbx_position(purr_world *w)
{
    purr_text_use(&w->heap, NULL);
    const int32_t bone = purr_skinned_find_bone(w->Probe.fbxPose.data, purr_str_from_cstr("Bone0"));
    const purr_bone_transform *at = purr_list_read(&w->heap, w->Probe.fbxPose.transforms, bone, sizeof *at);
    return at ? at->position.x : 12345.0f;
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

PURR_TEST(animations_import_checked_catalogs_without_geometry)
{
    start();
    if (world.Probe.firstFailure) printf("    check %d failed\n", world.Probe.firstFailure);
    PURR_CHECK(world.Probe.checks == 21 && world.Probe.passed == 21);
    PURR_CHECK(position(&world) == -6.0f && fbx_position(&world) == -2.0f);
    static const char *const names[] = {"movement", "fbxAscii", "fbxBinary"};
    for (uint32_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        const purr_pack_entry *entry = purr_pack_find(names[i], PURR_PACK_LIST);
        PURR_REQUIRE(entry != NULL);
        const purr_list *source = purr_list_at((purr_list){purr_pack_handle(entry)}, 0, sizeof(purr_list));
        PURR_REQUIRE(source != NULL);
        const purr_list data = *source;
        const uint8_t *bytes = purr_list_at(data, 0, 1u);
        purr_skinned_data_view view;
        PURR_REQUIRE(purr_skinned_data_open(bytes, (size_t)purr_list_count(data), &view));
        PURR_CHECK(view.vertices == 0 && view.indices == 0 && view.clips == 1);
    }
    purr_world_free(&world);
    purr_pack_unload();
}

PURR_TEST(animations_owned_catalogs_survive_pack_unload_snapshots_and_serialization)
{
    start();
    purr_world_copy(&copy, &world);
    const uint64_t old_hash = purr_world_hash(&copy);
    purr_pack_unload();
    purr_world_tick(&world);
    PURR_CHECK(position(&world) == -12.0f && position(&copy) == -6.0f);
    PURR_CHECK(fbx_position(&world) == -3.0f && fbx_position(&copy) == -2.0f);
    PURR_CHECK(purr_world_hash(&copy) == old_hash);
    purr_world_tick(&copy);
    PURR_CHECK(same(&world, &copy));
    purr_world_free(&copy);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    purr_world_pack(&world, bytes, size);
    PURR_REQUIRE(purr_world_unpack(&copy, bytes, size));
    free(bytes);
    PURR_CHECK(same(&world, &copy));
    for (int i = 0; i < 60; i++) purr_world_tick(&world);
    const uint64_t used = purr_heaps_used(&world.heap);
    for (int i = 0; i < 100; i++) purr_world_tick(&world);
    PURR_CHECK(purr_heaps_used(&world.heap) == used && world.Probe.passed == world.Probe.checks);
    purr_world_free(&copy);
    purr_world_free(&world);
}

PURR_TEST(animations_changed_canonical_data_is_rejected_before_pack_replacement)
{
    start();
    const purr_pack_entry *before = purr_pack_find("movement", PURR_PACK_LIST);
    PURR_REQUIRE(before != NULL);
    uint8_t *clone = malloc(purr_game_pack_size);
    memcpy(clone, purr_game_pack, purr_game_pack_size);
    size_t model = 0;
    for (; model + PURR_SKINNED_HEADER_SIZE <= purr_game_pack_size; model++) {
        if (memcmp(clone + model, "TSKN", 4) == 0) break;
    }
    PURR_REQUIRE(model + PURR_SKINNED_HEADER_SIZE <= purr_game_pack_size);
    purr_skinned_data_view view;
    uint32_t size;
    memcpy(&size, clone + model + 8, sizeof size);
    PURR_REQUIRE(size <= purr_game_pack_size - model && purr_skinned_data_open(clone + model, size, &view));
    // A finite duration change remains a valid portable animation blob.
    const float duration = 2.0f;
    memcpy(clone + model + view.clip_at + 16u, &duration, sizeof duration);
    PURR_REQUIRE(purr_skinned_data_validate(clone + model, size));
    PURR_CHECK(!purr_assets_load(clone, purr_game_pack_size));
    PURR_CHECK(purr_pack_find("movement", PURR_PACK_LIST) == before);
    purr_world_tick(&world);
    PURR_CHECK(position(&world) == -12.0f && world.Probe.passed == world.Probe.checks);
    PURR_CHECK(purr_assets_load(purr_game_pack, purr_game_pack_size));
    free(clone);
    purr_world_free(&world);
    purr_pack_unload();
}
