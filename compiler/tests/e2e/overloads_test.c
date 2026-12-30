#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;

static void one_tick(void)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
}

static bool text_is(const purr_text field, const char *expected)
{
    return strcmp(purr_str_c(purr_text_read(&world.heap, field)), expected) == 0;
}

PURR_TEST(overloads_defaults_fill_what_a_call_leaves_out)
{
    one_tick();
    PURR_CHECK(world.Log.plain == 20.0f);   // multiplier = BASE
    PURR_CHECK(world.Log.two == 30.0f);     // crit = false
    PURR_CHECK(text_is(world.Log.label, "none x3")); // Text, and an operator on constants
    PURR_CHECK(world.Log.offset.x == 2.0f && world.Log.offset.y == 4.0f); // A constructor
    PURR_CHECK(world.Log.maybe == -1 && world.Log.some == 4); // null, the nothing of a T?
    PURR_CHECK(world.Log.small == 10);      // An int constant where a byte goes
    PURR_CHECK(world.Log.sum == 16.0f);     // A list
}

PURR_TEST(overloads_arguments_go_by_name)
{
    one_tick();
    PURR_CHECK(world.Log.named == 40.0f);     // crit, past multiplier
    PURR_CHECK(world.Log.reordered == 30.0f); // In another order than the parameters'
    PURR_CHECK(world.Log.element == 2.5f);    // The last one, past two
    PURR_CHECK(text_is(world.Log.named_label, "none x5"));
    PURR_CHECK(world.Log.sharpened == 6.0f);  // A mut method: Sharpen(), then Sharpen(by: 2)
}

// Pack(ones: Step(n), hundreds: Step(n), tens: Step(n)): each Step runs in its
// turn as written, whatever order the parameters are in and C would pick.
PURR_TEST(overloads_named_arguments_run_in_the_order_written)
{
    one_tick();
    PURR_CHECK(world.Log.order == 231);
}

PURR_TEST(overloads_context_typed_lists_keep_nested_out_locals_in_written_order)
{
    one_tick();
    PURR_CHECK(world.Log.listedOut == 210);
    PURR_CHECK(world.Log.namedListedOut == 420);
    PURR_CHECK(world.Log.nestedListedOut == 660);
    PURR_CHECK(world.Log.arrayListedOut == 840);
    PURR_CHECK(world.Log.setListedOut == 250);
    PURR_CHECK(world.Log.contextualList == 2560);
    PURR_CHECK(world.Log.listCalls == 5);
}

PURR_TEST(overloads_a_call_picks_by_its_arguments)
{
    one_tick();
    PURR_CHECK(world.Log.weapon == 13.0f); // Damage(float, Weapon)
    PURR_CHECK(world.Log.whole == 110.0f); // Damage(int): its own type over one it converts to
    PURR_CHECK(world.Log.swings == 75.0f); // Swing(), Swing(float), Swing(int, float = 1) twice
    PURR_CHECK(world.Log.twice == 6.0f);   // From another of the type's methods
    PURR_CHECK(world.Log.byte_or_float == 1); // A byte goes to an int rather than a float or a long
    PURR_CHECK(world.Log.exact == 123);
    PURR_CHECK(world.Log.worth == 3151); // Worth<int>(int, int) passes on to Worth(int, int, int), or is 1
    PURR_CHECK(world.Log.reach == 130.0f); // The same for a method: 2 * (1 + 4 + 10), and its own 100
}

// A block isn't an argument: Repeat's defaults and names are those before it,
// and of two named Each, the call with a block is the one that takes one.
PURR_TEST(overloads_blocks_and_tasks_take_them_too)
{
    one_tick();
    PURR_CHECK(world.Log.blocks == 232); // Repeat() twice, Repeat(step: 2, times: 6) three times, Each(2) twice
    PURR_CHECK(world.Log.counted == 300);
    PURR_CHECK(world.Log.picked == 13);  // 7 + 1 + 5
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    PURR_CHECK(world.Log.later == 43);   // Later(log) and Later(log, add: 40), each a tick later
}

// Two systems named Move: Between runs after the players' and before the
// enemies', which [After] and [Before] name with their parameters.
PURR_TEST(overloads_systems_share_a_name)
{
    one_tick();
    PURR_CHECK(world.Log.between == 1.0f); // The player moved by 1; the enemy, which moves by 2, hadn't
    purr_world_tick(&world);
    PURR_CHECK(world.Log.between == 1.0f); // 1 + (2 - 2)
}

// Heard of a Hit and Heard of a Heal take the same components, and Age is a system and a function.
PURR_TEST(overloads_handlers_and_a_system_beside_a_function_share_a_name)
{
    one_tick();
    for (int i = 0; i < 2; i++) purr_world_tick(&world);
    PURR_CHECK(world.Log.aged % 100 == 27); // 10 - 3 + 20
    PURR_CHECK(world.Log.aged >= 200);      // ...and Age each tick
}

PURR_TEST(overloads_the_engines_functions_take_names)
{
    one_tick();
    purr_local_init(&local);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Readout.toward == 6.0f); // From 4 to 10 by a step of 2, in whatever order they're written
    PURR_CHECK(local.Readout.roll == 7);      // NextInt with a min, picked by its name: from 7 up to 8, 8 excluded
}
