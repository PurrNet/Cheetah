// What a stop by a function ends (task_stops.purr). `time.tick` is 0 in the first tick run; the three alarms start
// their tasks in tick 1. In tick 2 the first ends its Nested, its Started and its later call, the second nothing,
// and the third its Inner. Worked out by hand:
//
//   tick 1   Each alarm has a Nested, a Started, the Inner its Started started and a Ring_Later: four tasks, one of
//            them an Inner. The Inner its Nested awaits is in Nested's own frame, and is no task of the entity's.
//            The later call is counted in the line after it is asked for.
//   tick 2   The first alarm's three are ended by their functions. What is left of it is the Inner its Started
//            started: one task, an Inner (11). The second has its four (41). The third's Inner is ended by that
//            name, which is the task its Started started and not the call in its Nested's frame: three tasks, no
//            Inner (30).
//   tick 4   The waits of three ticks end, and the later call's (a tenth of a second is three ticks of thirty). The
//            first alarm: the Inner that was a task of its own runs its last line, the one in Nested's frame ended
//            with Nested, neither function goes on, and nothing rings. The second: both Inners end, both functions
//            go on (Started in that pass or the next), and it rings once. The third: the Inner in Nested's frame
//            runs its last line and Nested goes on; the task Started awaits was ended, so its last line never runs
//            and Started goes no further (it has ended with what it awaited: no task is left at tick 8); it rings.

#include <stdint.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity alarms[3];

static Alarm alarm(const int i)
{
    return purr_get_Alarm(&world, alarms[i]);
}

PURR_TEST(a_stop_by_a_function_ends_what_it_awaits_in_its_frame_and_not_the_task_it_started)
{
    purr_world_init(&world, 1.0f / 30.0f);
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Alarm(&world, e)) alarms[purr_get_Alarm(&world, e).stops == 1 ? 0 : purr_get_Alarm(&world, e).stops == 0 ? 1 : 2] = e;
    }
    purr_world_tick(&world); // Tick 0
    purr_world_tick(&world); // Tick 1
    for (int i = 0; i < 3; i++) {
        PURR_CHECK(alarm(i).nested == 1 && alarm(i).started == 1 && alarm(i).invoking && alarm(i).inners == 1);
    }
    purr_world_tick(&world); // Tick 2
    PURR_CHECK(alarm(0).left == 11 && alarm(1).left == 41 && alarm(2).left == 30);

    for (int i = 0; i < 4; i++) purr_world_tick(&world); // Ticks 3 to 6
    PURR_CHECK(alarm(0).inStarted == 1 && alarm(0).inNested == 0);
    PURR_CHECK(alarm(0).nested == 1 && alarm(0).started == 1 && alarm(0).rung == 0);
    PURR_CHECK(alarm(1).inStarted == 1 && alarm(1).inNested == 1);
    PURR_CHECK(alarm(1).nested == 2 && alarm(1).started == 2 && alarm(1).rung == 1);

    // The third: its Inner ended by that name. The one in Nested's frame was none of them, and Nested went on after
    // it; the task Started awaits never ran its last line, and Started went no further
    PURR_CHECK(alarm(2).inStarted == 0 && alarm(2).inNested == 1);
    PURR_CHECK(alarm(2).nested == 2 && alarm(2).started == 1 && alarm(2).rung == 1);

    for (int i = 0; i < 6; i++) purr_world_tick(&world); // Nothing comes later
    PURR_CHECK(alarm(0).inStarted == 1 && alarm(0).inNested == 0 && alarm(0).rung == 0);
    PURR_CHECK(alarm(0).nested == 1 && alarm(0).started == 1 && alarm(1).rung == 1);
    PURR_CHECK(alarm(2).inStarted == 0 && alarm(2).started == 1 && alarm(2).rung == 1);
    // No task is left to any of them: the Started whose awaited task was ended has ended with it
    PURR_CHECK(alarm(0).after == 0 && alarm(1).after == 0 && alarm(2).after == 0);
    PURR_CHECK(world.purr_tasks_function_Nested.count == 0 && world.purr_tasks_function_Started.count == 0);
    PURR_CHECK(world.purr_tasks_function_Inner.count == 0 && world.purr_tasks_function_Ring_Later.count == 0);
    purr_world_free(&world);
}
