#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

// What the view read at the last frame (blend_shapes.purr's Show): how many models it handed over, and whether the
// first had the corners of the match's stored model, and the second those of the model the view shaped itself.
static int saw_models;
static bool saw_stored, saw_inline;

void SawShaped(const int32_t which, const Corner *corners, const int32_t count)
{
    saw_models++;
    if (count != 3) return;
    if (which == 0) saw_stored = corners[1].position.y == -2.0f && corners[0].position.y == 0.125f;
    if (which == 1) saw_inline = corners[1].position.y == -1.0f && corners[0].position.y == 0.5f && corners[2].tag == 7.0f;
}

PURR_TEST(blend_shapes_bake_in_the_match_survive_snapshots_and_are_read_by_views)
{
    purr_world world = {0}, snapshot = {0};
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    // [BlendShapes()] kept nothing: that model is in the pack as version 1, the others as version 2.
    int shapeless = 0, shaped = 0;
    for (size_t at = 0; at + 8 <= purr_game_pack_size; at += 4) {
        if (memcmp(purr_game_pack + at, "TSKN", 4) != 0) continue;
        shapeless += purr_game_pack[at + 4] == 1;
        shaped += purr_game_pack[at + 4] == 2;
    }
    PURR_CHECK(shapeless == 1 && shaped >= 2);
    purr_world_init(&world, 0.25f);
    purr_world_tick(&world);
    const ShapeProbe *p = &world.ShapeProbe;
    if (p->firstFailure) printf("    check %d failed\n", p->firstFailure);
    PURR_REQUIRE(p->checks == 27 && p->passed == p->checks);
    // The stored model's vertices are its own; its model bytes and indices the asset's.
    PURR_CHECK(purr_list_read_count(&world.heap, p->shaped.vertices) == 3);
    const Corner *moved = purr_list_read(&world.heap, p->shaped.vertices, 1, sizeof *moved);
    PURR_REQUIRE(moved);
    PURR_CHECK(moved->position.y == -0.5f && moved->tag == 7.0f);
    purr_world_copy(&snapshot, &world);
    const uint64_t hash = purr_world_hash(&snapshot);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    PURR_CHECK(p->passed == p->checks && p->checks == 30);
    moved = purr_list_read(&world.heap, p->shaped.vertices, 1, sizeof *moved);
    PURR_REQUIRE(moved);
    PURR_CHECK(moved->position.y == -2.0f);
    // The snapshot kept its own vertices, and ticks to the same world.
    PURR_CHECK(purr_world_hash(&snapshot) == hash);
    for (int i = 0; i < 3; i++) purr_world_tick(&snapshot);
    PURR_CHECK(purr_world_hash(&snapshot) == purr_world_hash(&world));
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    purr_world_pack(&world, bytes, size);
    PURR_REQUIRE(purr_world_unpack(&snapshot, bytes, size));
    PURR_CHECK(purr_world_hash(&snapshot) == purr_world_hash(&world));
    free(bytes);
    // A view reads both models' own shaped vertices: the stored model's jaw at 2, and the one it shapes with [1, 1].
    purr_local local = {0};
    purr_local_init(&local);
    purr_views views = {0};
    saw_models = 0;
    saw_stored = saw_inline = false;
    purr_frame(&world, NULL, 1, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(saw_models == 2);
    PURR_CHECK(saw_stored && saw_inline);
    purr_local_free(&local);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&snapshot);
    purr_world_free(&world);
    purr_pack_unload();
}
