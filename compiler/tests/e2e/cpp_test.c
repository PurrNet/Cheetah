#include "game.h"
#include "purr_test.h"

static purr_world world;

// The result after one tick. C++ keeps its counters between ticks, so the
// world ticks once, whichever test runs first.
static Result result(void)
{
    static bool ticked;
    if (!ticked) {
        purr_world_init(&world, 1.0f); // Loads Main, which spawns the result
        purr_world_tick(&world);
        ticked = true;
    }
    return purr_get_Result(&world, purr_entity_in_slot(&world.entities, 1));
}

PURR_TEST(cpp_a_global_is_constructed_before_the_game_runs)
{
    PURR_CHECK(result().started == 10);
}

PURR_TEST(cpp_classes_templates_and_virtual_functions)
{
    const Result r = result();
    PURR_CHECK(r.area == 9.0f);
    PURR_CHECK(r.largest == 12);
    PURR_CHECK(r.totals.count == 2); // A method, on the game's struct by address
    PURR_CHECK(r.totals.sum == 4.0f);
}

// new and delete are the code's own, over malloc and free: no C++ runtime
// defines them. Two bodies weighing 50, both alive, then neither.
PURR_TEST(cpp_new_and_delete_are_the_codes_own)
{
    PURR_CHECK(result().made == 5020);
}

PURR_TEST(cpp_a_functions_static_is_constructed_the_first_time_through)
{
    const Result r = result();
    PURR_CHECK(r.firstCall == 11);
    PURR_CHECK(r.secondCall == 12);
}
