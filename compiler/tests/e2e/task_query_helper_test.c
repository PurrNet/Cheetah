// A task's own query handed to a function that borrows one (task_query_helper.purr): the function finds the rows of
// the tick the task is in. Three foes are made with 3, 2 and 1 health, and each loses one a tick and is destroyed
// with its last, as the tick ends; a task goes on at a tick's end, once the tick's changes are made.
//
//   tick 1  `Begin` starts `Watch`, which sums the foes inside it, before `Drain`: 3 + 2 + 1 = 6. Then 2, 1, 0: the
//           third foe is gone as the tick ends.
//   tick 2  1, 0: the second is gone. `Watch` goes on: one foe with 1 health, so `Twice` is 2, a round is counted
//           and the sum (1) is written down. The handler's task goes on too: one foe.
//   tick 3  0: the last is gone. `Watch` goes on: no foe, the loop ends, and none are counted.

#include <stdint.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static int32_t woke(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Waker(&world, e)) return purr_get_Waker(&world, e).woke;
    }
    return -1;
}

PURR_TEST(task_query_helper_finds_each_ticks_rows)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Board.begun);
    PURR_CHECK(world.Board.sum == 6);
    PURR_CHECK(world.Board.rounds == 0 && world.Board.seen == 0 && world.Board.left == 0);
    PURR_CHECK(woke() == 0);
    purr_world_tick(&world);
    PURR_CHECK(world.Board.rounds == 1 && world.Board.seen == 1 && world.Board.left == 0);
    PURR_CHECK(woke() == 101);
    purr_world_tick(&world);
    PURR_CHECK(world.Board.rounds == 1 && world.Board.seen == 1 && world.Board.left == 10);
    purr_world_tick(&world);
    PURR_CHECK(world.Board.sum == 6 && world.Board.rounds == 1 && world.Board.seen == 1 && world.Board.left == 10);
    PURR_CHECK(woke() == 101);
    purr_world_free(&world);
}
