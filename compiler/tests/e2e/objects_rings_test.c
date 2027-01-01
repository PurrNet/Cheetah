#include "game.h"
#include "purr_test.h"

#include <string.h>

PURR_TEST(objects_rings)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    PURR_CHECK(world.Saw.ring == 8800 && world.Saw.there == 1); // The match's own is as it was
    PURR_CHECK(world.Saw.copied == 99 && world.Saw.twice == 33);
    PURR_CHECK(world.Saw.web == 303240); // Each of 0 to 399 as often as it has neighbours
    PURR_CHECK(world.Saw.row == 5);
    char result[256] = {0};
    const uint32_t size = purr_game_api.match_result(&world, (uint8_t *)result, sizeof result - 1u); // (It says why the ring is empty, once)
    PURR_CHECK(size == strlen(result));
    PURR_CHECK(strcmp(result, "{\"straight\":{\"hp\":4,\"near\":[{\"hp\":5,\"near\":[]},{\"hp\":5,\"near\":[]}]},\"endless\":{\"hp\":0,\"near\":[]}}") == 0);
    purr_world_free(&world);
}
