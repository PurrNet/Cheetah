// A call leaves an async function's queries out (task_query_own.purr): the task finds its rows itself, in the tick it
// goes on in. Three foes are made with 3, 2 and 1 health, the last two with a Mark, and each grows by ten in every
// tick, so their sum is 6 before tick 1, 36 as it ends, 66 as tick 2 ends and 96 as tick 3 ends. A task goes on at a
// tick's end, once the tick's systems are done, so no number below depends on which of `Start` and `Grow` runs first.
//
//   before  `Setup` starts `Seen`, which waits a tick. A task started before the first tick counts from that tick, as
//           one started in it does, so it goes on as tick 2 ends.
//   tick 1  `Start` starts everything else; each waits before it goes through a query.
//   tick 2  As it ends, in the order they started: `Seen` sums 23 + 22 + 21 = 66, through a function it hands its
//           query to. `Hunt` sums the same 66 in a loop of its own. `Count` with 100: two marked foes, 200, and
//           the unmarked one's 23 once, 223; `Count` with 1000 and twice: 2000 + 46, so 2269 in all. `Tag`
//           with its default 7 for three foes, 21, and with 5 from `Kick`, 15: 36. `Outer` goes on in `Total`: 66
//           twice, 132; then starts `Now`, which runs its loop there and then, inside `Outer`'s step, 66, and waits;
//           `Outer` adds 1: 67. The `Total` it kept the handle of ran in the same pass: 66 three times, 198, which
//           `Outer` has by the next tick's end at the latest.
//   tick 3  `Now` goes on: 67 + 1000.

#include <stdint.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static Hunter hunter(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Hunter(&world, e)) return purr_get_Hunter(&world, e);
    }
    return (Hunter){0};
}

PURR_TEST(task_query_own_finds_the_rows_of_the_tick_it_goes_on_in)
{
    purr_world_init(&world, 1.0f / 30.0f);
    PURR_CHECK(world.Board.seen == 0);
    purr_world_tick(&world);
    Hunter h = hunter();
    PURR_CHECK(h.started);
    PURR_CHECK(world.Board.seen == 0);
    PURR_CHECK(h.sum == 0 && h.marks == 0 && h.got == 0 && h.kept == 0 && h.late == 0 && world.Board.tagged == 0);
    purr_world_tick(&world);
    h = hunter();
    PURR_CHECK(world.Board.seen == 66);
    PURR_CHECK(h.sum == 66);
    PURR_CHECK(h.marks == 223 + 2046);
    PURR_CHECK(world.Board.tagged == 21 + 15);
    PURR_CHECK(h.got == 132);
    PURR_CHECK(h.late == 67);
    purr_world_tick(&world);
    h = hunter();
    PURR_CHECK(h.kept == 198);
    PURR_CHECK(h.late == 1067);
    purr_world_tick(&world);
    h = hunter();
    PURR_CHECK(world.Board.seen == 66 && world.Board.tagged == 36);
    PURR_CHECK(h.sum == 66 && h.marks == 2269 && h.got == 132 && h.kept == 198 && h.late == 1067);
    purr_world_free(&world);
}
