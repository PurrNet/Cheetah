// What task_told_to_end.purr's tasks say, worked out by hand. Each lamp's starts in tick 1 and goes on in tick 2's pass:
//
//   1   stops itself in tick 2 and says the line after; its next wait ends it
//   2   ...and what it would await next never starts
//   3   its inner stops it in tick 2, and goes on to its own end: ticks 3 and 5. The outer goes no further
//   4   ...and the one between them goes on too, in tick 5 and 6
//   5   as 3, by its function's name, and named again in tick 4: it has ended already
//   6   every task of its entity: the inner ends at its next wait too
//   7   the inner stops it and ends in the same step: the outer goes no further
//   8   as 3, its handle cancelled again in tick 4
//   9   as 1, in a function that only awaits it
//   10  as 3, in a function that only awaits it
//   11  as 5, by the name of a function that only awaits it
//   12  as 3, but the outer is no [Coroutine]: it ends where its inner waits
//   13  as 1, by the name of a function that only awaits it
//   14  its inner names itself and the outer: it ends where its inner waits
//   15  as 5, and in tick 4 both are named

#include "game.h"
#include "purr_test.h"

#include <stdlib.h>

enum { TICKS = 10 };

static const int said[15][6] = {
    {21, 22},
    {21},
    {11, 22, 33, 54},
    {11, 22, 33, 54, 55, 66},
    {11, 22, 33, 54},
    {11, 22},
    {11, 22},
    {11, 22, 33, 54},
    {21, 22},
    {11, 22, 33, 54},
    {11, 22, 33, 54},
    {11, 22},
    {21},
    {11, 22},
    {11, 22, 33},
};

static void check(purr_world *w, const int ticks)
{
    int lamps = 0;
    for (uint32_t slot = 0; slot < w->entities.next_unused; slot++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, slot);
        if (purr_has_Round(w, e)) {
            const Round r = purr_get_Round(w, e);
            // Started in tick 1, a round each tick after it, whatever is awaited
            PURR_CHECK(r.nothing == ticks - 2 && r.inside == ticks - 2 && r.done == ticks - 2 && r.waits == ticks - 2);
            PURR_CHECK(r.plain == (ticks > 1 ? 100 : 0));
        }
        if (!purr_has_Lamp(w, e)) continue;
        lamps++;
        const Lamp lamp = purr_get_Lamp(w, e);
        const int *want = said[lamp.way - 1];
        int count = 0;
        while (count < 6 && want[count] && want[count] / 10 < ticks) count++;
        PURR_CHECK(purr_list_count(lamp.said) == count);
        for (int i = 0; i < count && i < purr_list_count(lamp.said); i++)
            PURR_CHECK(*(const int32_t *)purr_list_at(lamp.said, i, sizeof(int32_t)) == want[i]);
    }
    PURR_CHECK(lamps == 15);
}

PURR_TEST(a_task_told_to_end_by_its_own_code_goes_on_to_its_next_wait)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 30.0f);
    for (int tick = 0; tick < TICKS; tick++) {
        purr_world_tick(&w);
        if (tick) check(&w, tick + 1);
    }
    PURR_CHECK(w.purr_tasks_function_Outer.count == 0 && w.purr_tasks_function_Itself.count == 0);
    purr_world_free(&w);
}

// From every tick on, a copy of the world and one that came as bytes go the same way
PURR_TEST(a_task_on_its_way_out_is_part_of_the_world)
{
    static purr_world w, copy, sent;
    purr_world_init(&w, 1.0f / 30.0f);
    for (int from = 0; from < TICKS - 1; from++) {
        purr_world_tick(&w);
        purr_world_copy(&copy, &w);
        const uint32_t size = purr_world_pack(&w, NULL, 0);
        void *bytes = malloc(size);
        PURR_REQUIRE(bytes);
        PURR_REQUIRE(purr_world_pack(&w, bytes, size) == size);
        PURR_REQUIRE(purr_world_unpack(&sent, bytes, size));
        free(bytes);
        for (int tick = from + 1; tick < TICKS; tick++) {
            purr_world_tick(&copy);
            purr_world_tick(&sent);
            PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&sent));
        }
        check(&copy, TICKS);
        check(&sent, TICKS);
        purr_world_free(&copy);
        purr_world_free(&sent);
    }
    purr_world_free(&w);
}

PURR_TEST(and_so_does_one_of_this_machines)
{
    static purr_world w;
    static purr_local local;
    static purr_views views;
    purr_world_init(&w, 1.0f / 30.0f);
    purr_local_init(&local);
    enum { FRAMES = 8 };
    for (int i = 0; i < FRAMES; i++) purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    const int want[] = {11, 22, 33};
    PURR_CHECK(purr_list_count(local.Views.said) == 3);
    for (int i = 0; i < 3 && i < purr_list_count(local.Views.said); i++)
        PURR_CHECK(*(const int32_t *)purr_list_at(local.Views.said, i, sizeof(int32_t)) == want[i]);
    // A round a frame, as one that waits a frame goes round
    PURR_CHECK(local.Views.rounds == local.Views.waits && local.Views.rounds >= FRAMES - 2 && local.Views.rounds <= FRAMES);
    purr_local_free(&local);
    purr_world_free(&w);
}
