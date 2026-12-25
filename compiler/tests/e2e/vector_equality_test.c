#include "game.h"
#include "purr_test.h"

static purr_world world;

static Checks checked(void)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world); // Main's EarlySpawned fills the grid as the first tick ends, if it hasn't already
    purr_world_tick(&world);
    return world.Checks;
}

PURR_TEST(vectors_compare_whole)
{
    const Checks c = checked();
    PURR_CHECK(c.ints);
    PURR_CHECK(c.intsDiffer);
    PURR_CHECK(c.floats);
    PURR_CHECK(c.floatsDiffer);
    PURR_CHECK(c.fours);
    PURR_CHECK(c.doubles);
    PURR_CHECK(c.doublesDiffer);
    PURR_CHECK(c.defaults);
}

PURR_TEST(vectors_widen_as_arithmetic_does)
{
    const Checks c = checked();
    PURR_CHECK(c.widened);
    PURR_CHECK(c.widenedDiffer);
    PURR_CHECK(c.widenedDouble);
}

PURR_TEST(vector_components_compare_as_c_compares_floats)
{
    const Checks c = checked();
    PURR_CHECK(c.signedZero);
    PURR_CHECK(!c.nanEqual);
    PURR_CHECK(c.nanDiffer);
}

PURR_TEST(colors_compare_every_channel)
{
    const Checks c = checked();
    PURR_CHECK(c.colors);
    PURR_CHECK(c.alphaDiffers);
}

PURR_TEST(vector_equality_in_constants_and_defaults)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Checks.constants);
    PURR_CHECK(world.Checks.fieldDefault);
}

PURR_TEST(vector_equality_works_each_side_once)
{
    const Checks c = checked();
    PURR_CHECK(c.calls == 102); // int2(1, 0) == int2(2, 0) - int2(1, 0): two calls, left to right
}

PURR_TEST(lists_find_vectors_and_colors)
{
    const Checks c = checked();
    PURR_CHECK(c.found == 1);
    PURR_CHECK(c.index == 2);
    PURR_CHECK(c.removed);
    PURR_CHECK(c.colorFound);
}

PURR_TEST(vector_guards_skip_the_same_rows_indexed)
{
    const Checks c = checked();
    PURR_CHECK(c.matched == 2);
    PURR_CHECK(c.unmatched == 63);
}
