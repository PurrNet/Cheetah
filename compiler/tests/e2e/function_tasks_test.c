#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_local local;
static purr_views views;
static purr_devices devices;

// What the tasks of no world of their own were started with, in the order they went on
static int32_t marks[16];
static int marked;

void task_mark(const int32_t n)
{
    if (marked < 16) marks[marked++] = n;
}

static bool was_marked(const int32_t n)
{
    for (int i = 0; i < marked; i++) {
        if (marks[i] == n) return true;
    }
    return false;
}

static int32_t went(const purr_world *w, const int32_t at)
{
    return *(const int32_t *)purr_list_read(&w->heap, w->Tally.order, (uint32_t)at, sizeof(int32_t));
}

static void frame(const purr_world *w, const float seconds)
{
    purr_local_frame_time(&local, seconds);
#ifdef PURR_HAS_VIEW_CORRECTIONS
    purr_local_age_views(&local, seconds, 0.075f);
#endif
    purr_views_begin(&views, &devices);
    purr_frame(w, NULL, 1, w, NULL, 1.0f, &local, &views);
}

PURR_TEST(function_tasks_start_in_the_match_in_the_order_written)
{
    marked = 0;
    purr_world w = {0};
    purr_world_init(&w, 1.0f);
    purr_world_tick(&w);
    PURR_CHECK(w.Tally.sum == 14);                           // 2 + 3 * 4, each call in its turn
    PURR_CHECK(w.purr_tasks_function_Count.count == 9);      // Each waits in the match's table
    PURR_CHECK(w.purr_tasks_function_Later.count == 2);
    PURR_CHECK(w.Tally.counted == 0);
    purr_world_tick(&w);
    // A function's, two through another's, a sum's left to right, a method's, a block's function's and the block's
    static const int32_t first[] = {1, 10, 100, 2, 3, 4, 5, 7, 8};
    PURR_REQUIRE(purr_list_count(w.Tally.order) == 9);
    for (int32_t i = 0; i < 9; i++) PURR_CHECK(went(&w, i) == first[i]);
    PURR_CHECK(w.Tally.counted == 140);
    PURR_CHECK(w.Tally.rolled != 0);                         // It rolled with a sequence the function handed on
    PURR_REQUIRE(marked == 2);                               // The match's seconds: the tasks nothing decides ran there
    PURR_CHECK(marks[0] == 1 && marks[1] == 41);
    purr_world_tick(&w);
    purr_world_tick(&w);
    PURR_REQUIRE(purr_list_count(w.Tally.order) == 10);      // A task's own call of the function started one more
    PURR_CHECK(went(&w, 9) == 1000);
    PURR_CHECK(w.Tally.counted == 1140);
    PURR_CHECK(w.purr_tasks_function_Count.count == 0);
    // The same again in another world: a task's rolls are the match's
    purr_world again = {0};
    purr_world_init(&again, 1.0f);
    purr_world_tick(&again);
    purr_world_tick(&again);
    PURR_CHECK(again.Tally.rolled == w.Tally.rolled);
    purr_world_free(&again);
    purr_world_free(&w);
}

PURR_TEST(function_tasks_belong_to_the_entity_their_caller_runs_for)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f);
    purr_world_tick(&w); // Burn lights each fuse: a task a fuse, started by a function
    PURR_CHECK(w.purr_tasks_function_Blow.count == 2);
    purr_world_tick(&w); // The first fuse is destroyed, and its task goes with it
    purr_world_tick(&w);
    PURR_CHECK(w.purr_tasks_function_Blow.count == 1);
    PURR_CHECK(w.Tally.booms == 0);
    // The arena's handler's function started a task, whose crate joined the arena
    PURR_CHECK(purr_world_entity_count(&w) == 4); // Main, the arena, its crate, the second fuse
    purr_world_tick(&w);
    PURR_CHECK(w.Tally.booms == 2);               // Only the second fuse's
    PURR_CHECK(w.purr_tasks_function_Blow.count == 0);
    purr_world_tick(&w);
    purr_world_tick(&w);
    PURR_CHECK(purr_world_entity_count(&w) == 2); // The arena unloaded, and the crate went with it
    purr_world_free(&w);
}

PURR_TEST(function_tasks_start_on_this_machine_from_views_and_local_handlers)
{
    marked = 0;
    purr_world w = {0};
    purr_world_init(&w, 1.0f);
    purr_local_init(&local);
    purr_world_tick(&w);
    marked = 0; // The match's own are another test's
    frame(&w, 0.25f);
    // Menu's two, through one function and two; its handler's one, started with no match to hand on
    PURR_CHECK(local.purr_tasks_function_Flow.count == 3);
    PURR_CHECK(local.purr_tasks_function_Watch.count == 2); // One a fuse, each its fuse's
    PURR_CHECK(local.purr_tasks_function_Gaze.count == 2);  // ...and one a fuse that takes the fuse, through a function
    PURR_CHECK(local.Desk.gazed == 2);                      // Each read its own fuse's age as it started: 1 and 1
    PURR_CHECK(local.purr_tasks_function_Later.count == 2); // The task nothing decides, in the local world this time
    PURR_CHECK(w.purr_tasks_function_Later.count == 2);     // ...beside the match's own two
    PURR_CHECK(local.Desk.heard == 3);
    const purr_str note = purr_text_read(&local.heap, local.Desk.note);
    PURR_CHECK(note.bytes == 9 && memcmp(note.ptr, "asked ana", 9) == 0);
    PURR_CHECK(local.Desk.flows == 0);
    // The first fuse goes: the task its view's function started ends with it
    purr_world_tick(&w);
    purr_world_tick(&w);
    marked = 0;
    frame(&w, 0.25f);
    PURR_CHECK(local.Desk.watched == 2);
    PURR_CHECK(local.purr_tasks_function_Watch.count == 0);
    PURR_CHECK(local.Desk.gazed == 25);                     // The second fuse's alone, with the fuse as it is now: 20 + 3
    PURR_CHECK(local.purr_tasks_function_Gaze.count == 0);
    frame(&w, 0.25f);
    PURR_CHECK(local.Desk.flows == 111);
    PURR_CHECK(marked == 0);
    frame(&w, 0.25f);
    frame(&w, 0.25f);
    PURR_CHECK(marked == 2 && was_marked(2) && was_marked(3)); // This machine's seconds
    PURR_CHECK(local.purr_tasks_function_Later.count == 0);
    purr_local_free(&local);
    purr_world_free(&w);
}
