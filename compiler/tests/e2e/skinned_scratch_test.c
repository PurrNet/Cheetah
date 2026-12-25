#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static uint64_t expected_mark;
static uint32_t observed;
static uint32_t bad_marks;
static uint32_t models; // The entities whose view read the whole model from its own copy

void skinned_scratch_observe(const int32_t index)
{
    if (index != (int32_t)observed || purr_scratch_mark() != expected_mark) bad_marks++;
    observed++;
}

// What the view read of its copy of the model (rest.gltf: a quad of two triangles, the root and two nodes).
void skinned_scratch_model(const int32_t vertices, const int32_t indices, const int32_t bones)
{
    models += vertices == 4 && indices == 6 && bones == 3;
}

PURR_TEST(skinned_struct_temporaries_reclaim_scratch_after_each_entity_and_frame)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world world = {0};
    purr_local local = {0};
    purr_views views = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    purr_local_init(&local);
    expected_mark = purr_scratch_mark();
    bad_marks = 0u;
    for (uint32_t frame = 0; frame < 16u; frame++) {
        observed = 0u;
        models = 0u;
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        PURR_CHECK(observed == 32u);
        PURR_CHECK(bad_marks == 0u);
        PURR_CHECK(purr_scratch_mark() == expected_mark);
        PURR_CHECK(models == 32u);
        // Keep failures bounded even when testing a compiler without cleanup.
        purr_scratch_reset(expected_mark);
    }
    purr_local_free(&local);
    purr_world_free(&world);
    purr_pack_unload();
}
