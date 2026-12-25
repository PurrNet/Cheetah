#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

PURR_TEST(animation_lookup_owns_outputs_resets_failures_and_preserves_snapshots)
{
    purr_world world = {0}, snapshot = {0};
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 0.25f);
    purr_world_tick(&world);
    if (world.Probe.firstFailure) printf("    check %d failed\n", world.Probe.firstFailure);
    PURR_REQUIRE(world.Probe.checks == 24 && world.Probe.passed == world.Probe.checks);
    purr_world_copy(&snapshot, &world);
    const uint64_t hash = purr_world_hash(&snapshot);
    const uint64_t used = purr_heaps_used(&world.heap);
    purr_pack_unload();
    for (int i = 0; i < 32; i++) purr_world_tick(&world);
    PURR_CHECK(world.Probe.passed == world.Probe.checks && purr_world_hash(&snapshot) == hash);
    PURR_CHECK(purr_heaps_used(&world.heap) == used);
    for (int i = 0; i < 32; i++) purr_world_tick(&snapshot);
    PURR_CHECK(purr_world_hash(&snapshot) == purr_world_hash(&world));
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    purr_world_pack(&world, bytes, size);
    PURR_REQUIRE(purr_world_unpack(&snapshot, bytes, size));
    PURR_CHECK(purr_world_hash(&snapshot) == purr_world_hash(&world));
    free(bytes);
    purr_world_free(&snapshot);
    purr_world_free(&world);
}
