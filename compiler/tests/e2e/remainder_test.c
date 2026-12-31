#include "game.h"
#include "purr_test.h"

#include <math.h>

static purr_world world;

PURR_TEST(remainder_of_floats)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Sums.start == 2.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Sums.angle == 5.25f);
    PURR_CHECK(world.Sums.left == 1.25f);
    PURR_CHECK(world.Sums.back == -90.0f);
    PURR_CHECK(world.Sums.wrapped == 270.0f);
    PURR_CHECK(world.Sums.both.x == 1.5f && world.Sums.both.y == -1.5f);
    PURR_CHECK(world.Sums.mixed == 2.0f);
    PURR_CHECK(isnan(world.Sums.none));
    PURR_CHECK(world.Sums.whole == -1);
    PURR_CHECK(world.Sums.order == 1.5f && world.Sums.calls == 2);
}

PURR_TEST(remainder_of_doubles)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Sums.turned == 5.25);
    purr_world_tick(&world);
    PURR_CHECK(world.Sums.wide == 1.25);
    PURR_CHECK(world.Sums.far == fmod(1e300, 7.0));
    PURR_CHECK(world.Sums.beside == -2.0);
    PURR_CHECK(world.Sums.parts.x == 1.5 && world.Sums.parts.y == -1.5 && world.Sums.parts.z == 1.0);
    PURR_CHECK(isnan(world.Sums.unsaid));
}

PURR_TEST(conditional_of_what_may_be_nothing)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Best.picked == 4);
    PURR_CHECK(world.Best.other == 9);
    PURR_CHECK(world.Best.either == 1);
    PURR_CHECK(world.Best.nothing);
}
