#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;
static purr_world world, copy;

static void start(void)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 0.25f);
    purr_world_tick(&world);
    if (world.Probe.firstFailure) printf("    check %d of %d failed\n", world.Probe.firstFailure, world.Probe.checks);
    PURR_REQUIRE(world.Probe.checks >= 35 && world.Probe.passed == world.Probe.checks);
}

static bool same(const purr_world *a, const purr_world *b)
{
    const uint32_t size = purr_world_pack(a, NULL, 0);
    if (purr_world_pack(b, NULL, 0) != size) return false;
    uint8_t *x = malloc(size), *y = malloc(size);
    purr_world_pack(a, x, size);
    purr_world_pack(b, y, size);
    const bool equal = !memcmp(x, y, size) && purr_world_hash(a) == purr_world_hash(b);
    free(x);
    free(y);
    return equal;
}

PURR_TEST(retargeting_automatic_manual_references_and_prepared_maps)
{
    start();
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&world);
    purr_pack_unload();
}

PURR_TEST(retargeting_owned_profiles_maps_poses_snapshot_and_pack)
{
    start();
    purr_world_copy(&copy, &world);
    const uint64_t before = purr_world_hash(&copy);
    purr_world_tick(&world);
    PURR_CHECK(world.Probe.height != copy.Probe.height && purr_world_hash(&copy) == before);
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
    for (int i = 0; i < 12; i++) {
        purr_world_tick(&world);
        purr_world_tick(&copy);
    }
    PURR_CHECK(same(&world, &copy) && world.Probe.passed == world.Probe.checks);
    const uint64_t used = purr_heaps_used(&world.heap);
    for (int i = 0; i < 96; i++) purr_world_tick(&world);
    PURR_CHECK(purr_heaps_used(&world.heap) == used && world.Probe.passed == world.Probe.checks);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&copy);
    purr_world_free(&world);
    purr_pack_unload();
}
