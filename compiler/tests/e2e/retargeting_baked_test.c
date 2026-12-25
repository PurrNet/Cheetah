#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;
static purr_world world, copy;

PURR_TEST(retargeting_baked_profiles_and_ordinary_sampling)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 0.25f);
    purr_world_tick(&world);
    if (world.Probe.firstFailure) printf("    check %d of %d failed\n", world.Probe.firstFailure, world.Probe.checks);
    PURR_REQUIRE(world.Probe.checks >= 25 && world.Probe.passed == world.Probe.checks);
    purr_world_copy(&copy, &world);
    const uint64_t hash = purr_world_hash(&copy);
    purr_world_tick(&world);
    PURR_CHECK(purr_world_hash(&copy) == hash);
    purr_world_tick(&copy);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    purr_world_free(&copy);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    purr_world_pack(&world, bytes, size);
    memset(&copy, 0, sizeof copy);
    PURR_REQUIRE(purr_world_unpack(&copy, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    for (int i = 0; i < 8; i++) { purr_world_tick(&copy); purr_world_tick(&world); }
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world) && world.Probe.passed == world.Probe.checks);
    PURR_CHECK(purr_scratch_mark() == 0);
    // Every embedded profile list is authenticated before replacing a pack.
    uint8_t *changed = malloc(purr_game_pack_size);
    memcpy(changed, purr_game_pack, purr_game_pack_size);
    bool found = false;
    for (size_t i = 0; i + 20 < purr_game_pack_size; i++) {
        if (memcmp(changed + i, "PURRHUM1", 8)) continue;
        changed[i + 8] ^= 1;
        found = true;
        break;
    }
    PURR_REQUIRE(found);
    PURR_CHECK(!purr_assets_load(changed, purr_game_pack_size));
    free(changed);
    purr_world_free(&copy);
    purr_world_free(&world);
    purr_pack_unload();
}
