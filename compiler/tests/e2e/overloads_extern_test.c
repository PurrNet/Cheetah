#include "game.h"
#include "purr_test.h"

static purr_world world;

// C keeps its counter between ticks, so the world ticks once, whichever test runs first.
static const Log *ticked(void)
{
    static bool done;
    if (!done) {
        purr_world_init(&world, 1.0f);
        purr_world_tick(&world);
        done = true;
    }
    return &world.Log;
}

PURR_TEST(overloads_extern_c_is_passed_defaults)
{
    const Log *log = ticked();
    PURR_CHECK(log->scaled == 6.0f);     // by = 2
    PURR_CHECK(log->scaled_by == 15.0f);
    PURR_CHECK(log->total == 3.5f);      // A struct's default, by address
    PURR_CHECK(log->given == 11.0f);
}

PURR_TEST(overloads_extern_names_pick_parameters)
{
    const Log *log = ticked();
    PURR_CHECK(log->named == 8.0f); // c_scale(by: 4, value: 2)
    PURR_CHECK(log->digits == 21);  // ones is counted first, as written: c_digits(tens: 2, ones: 1)
}

PURR_TEST(overloads_extern_each_names_its_c_function)
{
    const Log *log = ticked();
    PURR_CHECK(log->floats == 3.5f); // c_mix_floats adds
    PURR_CHECK(log->ints == 12);     // c_mix_ints multiplies
}
