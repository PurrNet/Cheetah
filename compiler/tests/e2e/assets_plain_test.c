#include <stdio.h>

#include "assets_same.h"
#include "game.h"
#include "purr_test.h"

static purr_world world;

// A world of the game with no assets: the size and hash the one with assets has too.
PURR_TEST(assets_plain_world_is_the_same_as_with_assets)
{
    purr_world_init(&world, 1.0f / 60.0f);
    const uint64_t hash = purr_world_hash(&world);
    if (hash != ASSETS_EMPTY_WORLD_HASH) printf("assets_same.h: empty world hash 0x%016llx\n", (unsigned long long)hash);
    PURR_CHECK(hash == ASSETS_EMPTY_WORLD_HASH);
    purr_world_tick(&world);
    PURR_CHECK(world.Probe.heroWidth == 8);
    purr_world_free(&world);
}
