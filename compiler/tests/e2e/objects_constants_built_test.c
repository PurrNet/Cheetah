#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

PURR_TEST(objects_constants_built)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    static purr_world world, before;
    purr_world_init(&world, 1.0f);
    purr_world_init(&before, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.ruby == 3 && world.Seen.first == 3 && world.Seen.second == 3 && world.Seen.twins == 55);
    PURR_CHECK(world.Seen.left == 3 && world.Seen.right == 5 && world.Seen.primes == 8 && world.Seen.count == 8);
    purr_world_copy(&before, &world);
    const uint64_t hash = purr_world_hash(&world);
    uint64_t after = 0;
    for (int run = 0; run < 2; run++) { // And again, from the start
        for (int i = 0; i < 4; i++) purr_world_tick(&world);
        PURR_CHECK(world.Seen.ruby == 30 && world.Seen.first == 30 && world.Seen.second == 30 && world.Seen.twins == 66);
        PURR_CHECK(world.Seen.left == 30 && world.Seen.right == 6 && world.Seen.primes == 9 && world.Seen.count == 8);
        if (!run) after = purr_world_hash(&world);
        PURR_CHECK(purr_world_hash(&world) == after && after != hash);
        purr_world_copy(&world, &before);
        PURR_CHECK(purr_world_hash(&world) == hash);
    }
    purr_world_free(&before);
    purr_world_free(&world);
}
