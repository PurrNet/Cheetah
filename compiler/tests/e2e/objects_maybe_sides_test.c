#include "game.h"
#include "purr_test.h"

// objects_maybe_sides.purr says what each number is of; worked out by hand

PURR_TEST(a_side_that_is_new_beside_one_that_may_be_nothing_is_one_object)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    purr_world_tick(&w);
    const Board *board = &w.Board;
    PURR_CHECK(board->made == 1122);
    PURR_CHECK(board->found == 17);
    PURR_CHECK(board->nothing == 111);
    PURR_CHECK(board->instead == 431);
    PURR_CHECK(board->generic == 4118);
    PURR_CHECK(board->nested == 5 * 10000 + 19 * 100 + 70);
    PURR_CHECK(board->arms == 81 + 20 + 1000 + 6);
    PURR_CHECK(board->field == 7);
    PURR_CHECK(w.purr_stores[0].live_count == 5u); // The list's two, the board's, and the two that were kept
    purr_world_free(&w);
}
