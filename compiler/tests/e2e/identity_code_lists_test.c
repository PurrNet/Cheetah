// Code kept in fields that is handed a list and an object of the game's data, as the C# front end lowers it
// (compiler/csharp/tests/identity-code-lists, whose expected Purr this game is): what a method or a lambda kept in a
// field changes of what it's handed is the caller's. Each tick adds two lines of 3 to the Board's list (the second
// through a method handed the code and the list), sums it, takes one off it and raises the upgrade by 2.
#include "game.h"
#include "purr_test.h"

PURR_TEST(identity_code_lists_what_the_code_kept_changes_is_the_callers)
{
    static purr_world world;
    purr_world_init(&world, 1.0f / 30.0f);
    const purr_entity board = purr_entity_in_slot(&world.entities, 1);
    for (int32_t tick = 1; tick <= 3; tick++)
    {
        purr_world_tick(&world);
        const Board b = purr_get_Board(&world, board);
        PURR_CHECK(purr_list_count(b.lines) == tick); // Two added, one taken
        PURR_CHECK(b.forwarded == tick + 1);          // Counted through the list handed on, before one is taken
        PURR_CHECK(b.sum == 3 * (tick + 1) && b.after == 3 * tick && b.taken == 3 * tick);
        PURR_CHECK(b.upgrade.level == 2 * tick);
    }
    purr_world_free(&world);
}
