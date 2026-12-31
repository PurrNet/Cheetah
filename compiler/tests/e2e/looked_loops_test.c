#include <string.h>

#include "game.h"
#include "purr_test.h"

// looked_loops.purr: what each foreach over another entity's list, map, set or array read, which its body changed.

static purr_world world;
static purr_local local;
static purr_views views;

PURR_TEST(a_foreach_over_another_entitys_reads_what_is_there_each_round)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    const Told t = purr_get_Told(&world, world.Board.told);
    PURR_CHECK(t.few == 10250);
    PURR_CHECK(t.grown == 1025007);   // Set, and added to
    PURR_CHECK(t.shrunk == 102);      // Of four, one fewer each round
    PURR_CHECK(t.cleared == 1);
    PURR_CHECK(t.mapped == 1060);
    PURR_CHECK(t.mapGrown == 106090);
    PURR_CHECK(t.picked == 3);
    PURR_CHECK(t.nested == 10250);    // The index is what it was as the loop began
    PURR_CHECK(t.another == 10251);   // ...and so is the entity
    PURR_CHECK(t.rowed == 304);
    PURR_CHECK(t.paired == 123459);
    PURR_CHECK(t.left == 13003);
    PURR_CHECK(t.made == 13003);
    PURR_CHECK(t.within == 343645);
    PURR_CHECK(t.unchanged == 10202);
    PURR_CHECK(t.copied == 45600);
    PURR_CHECK(t.over == 13);
    PURR_CHECK(t.whole == 10607);
    PURR_CHECK(t.handed == 1020304);
    const purr_str said = purr_text_read(&world.heap, t.said);
    PURR_CHECK(said.bytes == 14 && memcmp(said.ptr, "ada;ada again;", 14) == 0); // A round has its own text
    purr_world_free(&world);
}

PURR_TEST(a_foreach_that_waits_reads_what_is_there_by_then)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 30; i++) purr_world_tick(&world);
    const Told t = purr_get_Told(&world, world.Board.told);
    PURR_CHECK(t.waited == 1400308);
    PURR_CHECK(t.waitedMap == 1070);
    PURR_CHECK(t.waitedGone == 1); // It's gone by the second round
    purr_world_free(&world);
}

PURR_TEST(a_view_goes_through_a_local_entitys_as_it_changes_it)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    for (int i = 0; i < 3; i++) purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Desk.marked == 13004);
    purr_world_free(&world);
    purr_local_free(&local);
}
