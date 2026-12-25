#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;
static uint64_t mark, expected;

void MeasureFreshStart(void)
{
    const purr_list data = purr_pack_skinned_of(purr_pack_find("character", PURR_PACK_SKINNED), sizeof(Vertex3)).data;
    mark = purr_scratch_mark();
    purr_list transforms = {0};
    PURR_REQUIRE(purr_skinned_rest(data, &transforms, PURR_IN_SCRATCH));
    expected = purr_scratch_mark() - mark;
    purr_scratch_reset(mark);
}
bool MeasureFreshEnd(void)
{
    // A fresh pose owns exactly its constructor's allocation: no extra copy.
    return purr_scratch_mark() - mark == expected;
}
static bool same(const purr_world *a, const purr_world *b)
{
    const uint32_t size = purr_world_pack(a, NULL, 0);
    if (purr_world_pack(b, NULL, 0) != size) return false;
    uint8_t *x = malloc(size), *y = malloc(size);
    purr_world_pack(a, x, size); purr_world_pack(b, y, size);
    const bool equal = !memcmp(x, y, size) && purr_world_hash(a) == purr_world_hash(b);
    free(x); free(y);
    return equal;
}
PURR_TEST(fresh_values_avoid_copies_without_aliasing_or_changing_branch_effects)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world world = {0}, copy = {0};
    purr_world_init(&world, 0.25f);
    for (int i = 0; i < 6; i++) purr_world_tick(&world);
    if (world.Probe.firstFailure) printf("    check %d of %d failed\n", world.Probe.firstFailure, world.Probe.checks);
    PURR_REQUIRE(world.Probe.checks >= 60 && world.Probe.checks == world.Probe.passed);
    purr_world_copy(&copy, &world);
    const uint64_t hash = purr_world_hash(&copy);
    purr_world_tick(&world);
    PURR_CHECK(purr_world_hash(&copy) == hash);
    purr_world_tick(&copy);
    PURR_CHECK(same(&world, &copy));
    purr_world_free(&copy);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *data = malloc(size);
    purr_world_pack(&world, data, size);
    memset(&copy, 0, sizeof copy);
    PURR_REQUIRE(purr_world_unpack(&copy, data, size));
    free(data);
    purr_world_tick(&world); purr_world_tick(&copy);
    PURR_CHECK(same(&world, &copy) && world.Probe.checks == world.Probe.passed);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&copy); purr_world_free(&world);
    purr_pack_unload();
}
