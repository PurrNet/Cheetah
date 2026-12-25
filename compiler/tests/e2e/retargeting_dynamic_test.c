#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;
static purr_world world, copy;
static purr_world *active = &world;

int64_t StateHash(void) { return (int64_t)purr_world_hash(active); }
int32_t HeapUsed(void) { return (int32_t)purr_heaps_used(&active->heap); }

static void tick(purr_world *value)
{
    active = value;
    purr_world_tick(value);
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

PURR_TEST(retargeting_dynamic_owned_bakes_survive_inputs_pack_and_snapshots)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 0.25f);
    tick(&world);
    if (world.Probe.firstFailure) printf("    check %d of %d failed\n", world.Probe.firstFailure, world.Probe.checks);
    PURR_REQUIRE(world.Probe.checks >= 25 && world.Probe.checks == world.Probe.passed);
    purr_pack_unload();
    purr_world_copy(&copy, &world);
    const uint64_t hash = purr_world_hash(&copy);
    tick(&world);
    PURR_CHECK(purr_world_hash(&copy) == hash);
    tick(&copy);
    PURR_CHECK(same(&world, &copy));
    purr_world_free(&copy);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *data = malloc(size);
    purr_world_pack(&world, data, size);
    memset(&copy, 0, sizeof copy);
    PURR_REQUIRE(purr_world_unpack(&copy, data, size));
    free(data);
    PURR_CHECK(same(&world, &copy));
    for (int i = 0; i < 12; i++) { tick(&world); tick(&copy); }
    PURR_CHECK(same(&world, &copy) && world.Probe.passed == world.Probe.checks);
    const uint64_t used = purr_heaps_used(&world.heap);
    for (int i = 0; i < 60; i++) tick(&world);
    PURR_CHECK(purr_heaps_used(&world.heap) == used && world.Probe.passed == world.Probe.checks);
    PURR_CHECK(purr_scratch_mark() == 0);
    printf("    baked world hash: %llu\n", (unsigned long long)purr_world_hash(&world));
    PURR_CHECK(purr_world_hash(&world) == UINT64_C(1194802368129060859));
    purr_world_free(&copy);
    purr_world_free(&world);
}
