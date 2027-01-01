#include "game.h"
#include "purr_test.h"

// A foreach over a list, a map, a set or an array of an object's goes over the object's own, where the code comes to the
// object through another entity (`world.Get<Holder>(e).bag.list`) or a function (`BagOf(board).list`)
PURR_TEST(a_loop_through_an_object_sees_what_another_name_of_it_changes)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 80; i++) purr_world_tick(&w);
    const Board *const b = &w.Board;
    PURR_CHECK(b->grown == 43);
    PURR_CHECK(b->emptied == 1);
    PURR_CHECK(b->map == 39);
    PURR_CHECK(b->keys == 30);
    PURR_CHECK(b->four == 307);
    PURR_CHECK(b->byCall == 1043);
    PURR_CHECK(b->byCallFour == 1307);
    PURR_CHECK(b->byChoice == 2043);
    PURR_CHECK(b->inner == 43);
    PURR_CHECK(b->byIndex == 1043);
    PURR_CHECK(b->rows == 3);
    PURR_CHECK(b->rowsNow == 83);
    PURR_CHECK(b->pair == 3);
    PURR_CHECK(b->kept == 201);
    PURR_CHECK(b->keptNow == 42);
    PURR_CHECK(b->keptList == 2);
    PURR_CHECK(b->keptFour == 10);
    PURR_CHECK(b->elsewhere == 43);
    PURR_CHECK(b->handed == 43);
    PURR_CHECK(b->put == 3);
    PURR_CHECK(b->gone == 12);
    PURR_CHECK(b->same == 1800);
    PURR_CHECK(b->replaced == 10);
    PURR_CHECK(b->waited == 103);
    PURR_CHECK(b->waitedMap == 79); // 10 + 29, and the 40 a later tick puts there
    purr_world_free(&w);
}
