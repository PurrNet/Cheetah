#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

PURR_TEST(objects_assets_lent)
{
    static purr_world world;
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 1.0f);
    for (int tick = 0; tick < 3; tick++) { // The same each time: nothing changed an asset
        purr_world_tick(&world);
        PURR_CHECK(world.W.lines == 210); // Two notes of 5 letters
        PURR_CHECK(world.W.total == 37470);
        PURR_CHECK(world.W.longest == 5);
        PURR_CHECK(world.W.local == 205);
        PURR_CHECK(world.W.shared == 32); // The match's two names have one list, of 3, and the asset has 2
        PURR_CHECK(world.W.mapped == 32);
        PURR_CHECK(world.W.nested == 1);
        PURR_CHECK(world.W.lent == 37470 * 3 + 7 + 7);
        PURR_CHECK(world.W.each == 300 - 2 * 3);
        PURR_CHECK(world.W.begun == 11 * (tick + 1));
        PURR_CHECK(world.W.late == (tick ? 37470 + 300 : 0));
        PURR_CHECK(world.W.again == 0);
    }
    purr_world_free(&world);
    purr_pack_unload();
}
