// A task hands its query to a function (task_queries.purr): each call's answer is of the entities of the tick the
// task is in when it calls. The bodies, by the tick whose systems see them and by the tick's end, where tasks go on:
//
//   ticks 0 and 1: 1, 2, 4 (tagged)   their ends: the same
//   tick 2: the same                  its end: and 8
//   tick 3: 1, 2, 4 (tagged), 8       its end: 1, 2, 8 (the tagged one is destroyed)
//   tick 4: 1, 2, 8                   its end: and 16 (tagged)
//   tick 5: 1, 2, 8, 16 (tagged)      its end: the same
//
// 1 and 2 have a Health too, of 3 and 4, which Hurt takes one from at tick 3's end.
#include "game.h"
#include "purr_test.h"

PURR_TEST(task_queries_handed_to_a_function_are_of_the_tick_the_task_is_in)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f);
    purr_world_tick(&w); // Tick 0
    PURR_CHECK(w.Tally.counted == 7);       // 1 + 2 + 4: the system's own call
    PURR_CHECK(w.Tally.before == 0 && w.Tally.heard == 0);
    PURR_CHECK(w.Tally.hp == 7);
    purr_world_tick(&w); // Tick 1: Start starts Sweep, which runs to its first wait inside it, and sends Hit
    PURR_CHECK(w.Tally.counted == 707);
    PURR_CHECK(w.Tally.before == 7);        // The task's first, in the system that starts it: the same bodies
    PURR_CHECK(w.Tally.heard == 7 + 5);     // The handler's, at the tick's end
    PURR_CHECK(w.Tally.after == 0 && w.Tally.heardLater == 0);
    PURR_CHECK(w.purr_tasks_function_Sweep.count == 1);
    purr_world_tick(&w); // Tick 2: 8 is spawned, and is there at the tick's end, where Sweep goes on
    PURR_CHECK(w.Tally.counted == 70707);   // The system saw no 8 yet
    PURR_CHECK(w.Tally.after == 15);        // 1 + 2 + 4 + 8: the task did
    PURR_CHECK(w.Tally.chained == 1504);    // Through a function that hands it on: the sum, and how many
    PURR_CHECK(w.Tally.marked == 4);        // The query with a filter: the tagged one alone
    PURR_CHECK(w.Tally.found == 2);         // The first above 1, in the query's order
    PURR_CHECK(w.Tally.each == 3);          // A block, for each above 1: 2, 4 and 8
    PURR_CHECK(w.Tally.slow == 15004);      // An awaited function's own query gave 15, and its caller's counted 4
    PURR_CHECK(w.Tally.pulsed == 0);
    purr_world_tick(&w); // Tick 3: the tagged body is destroyed; the handler's task and Pulse go on
    PURR_CHECK(w.Tally.counted == 7070715);
    PURR_CHECK(w.Tally.heardLater == 1103 + 5); // 1 + 2 + 8, three of them
    PURR_CHECK(w.Tally.pulsed == 112);          // ...and for the entity whose task it is, its own Body beside them
    PURR_CHECK(w.Tally.last == 0);
    PURR_CHECK(w.Tally.hp == 4 * 7);            // Hurt went through the Healths at this tick's end, after its systems
    PURR_CHECK(w.Tally.later == 0);
    PURR_CHECK(w.purr_tasks_function_Later.count == 2); // ...and started a task for each row
    purr_world_tick(&w); // Tick 4: 16 is spawned, tagged
    PURR_CHECK(w.Tally.counted == 707071511);
    PURR_CHECK(w.Tally.hp == 4 * 7 + 2 + 3);    // What it wrote through the World it was handed
    PURR_CHECK(w.Tally.later == 23);            // Its tasks, in the rows' order, with what each row held by then
    purr_world_tick(&w); // Tick 5: Sweep's last
    PURR_CHECK(w.Tally.counted == 70707151127);
    PURR_CHECK(w.Tally.last == 2704016);    // (27 * 100 + 4) * 1000, and the tagged one that is there now
    PURR_CHECK(w.Tally.both == 1627);       // Two queries in one call: every body, and a hundred times the tagged
    PURR_CHECK(w.Tally.hp == 4 * 7 + 2 * 5);
    // What the calls after the first wait gave is as it was: nothing went through them again
    PURR_CHECK(w.Tally.before == 7 && w.Tally.after == 15 && w.Tally.chained == 1504 && w.Tally.marked == 4);
    PURR_CHECK(w.purr_tasks_function_Sweep.count == 0);
    PURR_CHECK(w.purr_tasks_function_Pulse.count == 0);
    PURR_CHECK(w.purr_tasks_function_Later.count == 0 && w.purr_tasks_function_Strike.count == 0);
    purr_world_free(&w);
}

// The same from a copy of the world taken while the tasks wait, as a rollback goes on from one: a task's query is
// nothing its frame keeps, so the copy's calls go through the copy's entities
PURR_TEST(task_queries_handed_to_a_function_go_through_the_world_the_task_is_in)
{
    purr_world w = {0}, copy = {0};
    purr_world_init(&w, 1.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&w);
    purr_world_copy(&copy, &w);
    for (int i = 0; i < 3; i++) purr_world_tick(&w);
    PURR_CHECK(copy.Tally.last == 0 && copy.Tally.heardLater == 0 && copy.Tally.pulsed == 0);
    for (int i = 0; i < 3; i++) purr_world_tick(&copy);
    PURR_CHECK(copy.Tally.last == 2704016 && copy.Tally.heardLater == 1108 && copy.Tally.pulsed == 112);
    PURR_CHECK(copy.Tally.both == 1627 && copy.Tally.later == 23 && copy.Tally.hp == 4 * 7 + 2 * 5);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&w));
    purr_world_free(&copy);
    purr_world_free(&w);
}
