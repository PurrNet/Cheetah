#include "game.h"
#include "purr_test.h"

// objects_sides.purr says what each number is of; worked out by hand

static const Unit *unit_of(const purr_world *w, const int id)
{
    static Unit found;
    const Unit *at = NULL;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e) || !purr_has_Unit(w, e) || purr_get_Unit(w, e).id != id) continue;
        PURR_CHECK(!at);
        found = purr_get_Unit(w, e);
        at = &found;
    }
    return at;
}

static int hp_in(const purr_world *w, const int id)
{
    const Unit *unit = unit_of(w, id);
    return unit ? unit->hp : -1;
}

PURR_TEST(objects_are_made_where_the_code_runs)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    purr_world_tick(&w);
    const Board *board = &w.Board;
    PURR_CHECK(board->one == 11);
    PURR_CHECK(board->conditions == 31);
    PURR_CHECK(board->instead == 6);
    PURR_CHECK(board->turns == 3);
    PURR_CHECK(board->loops == 1 + 2 + 3 + 4);
    PURR_CHECK(board->shared == 2);
    // One for `one`, one for the `&&` that goes on, one after `!yes ||`, one for `maybe`, four rounds of the while, one in the for
    PURR_CHECK(board->made == 9);
    purr_world_tick(&w);
    PURR_CHECK(board->made == 10 && board->spawned == 31);
    purr_world_tick(&w);
    PURR_CHECK(hp_in(&w, 1) == 1020 && !unit_of(&w, 2) && !unit_of(&w, 3) && !unit_of(&w, 5));
    PURR_CHECK(hp_in(&w, 4) == 1011 && hp_in(&w, 6) == 1006);
    PURR_CHECK(board->after == 1011 * 10000 + 1006); // The two units have the board's own
    purr_world_free(&w);
}
