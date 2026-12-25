// A sort with a comparison in async code (task_sort.purr). `time.tick` is 0 in the first tick run, the system starts
// the task and sends the event in tick 1, and a task goes on as the tick its wait ends in ends. Worked out by hand:
//
//   tick 1  Drill's first step, in the system's turn: the ranks 5 3 9 1 downwards, 9 5 3 1, and it waits. Then
//           Muster's, which awaits Settle: a copy of the ranks upwards, the lowest 1, and it waits. As the tick ends
//           the handler's task starts for the event, and waits.
//   tick 2  As it ends Drill goes on. Its kept list 8 3 6 1 by |2a - 5| + 3 (the 3 is the component's bias, 3 % 4):
//           14 4 10 6, so 3 1 6 8. The entries by score downwards, equal ones as they were: bob dee ann cid eve. The
//           mates by the hp the World gives: 10 20 30. And the handler's task goes on: the board's 9 2 7 4 5 1 by
//           how far each is from 6, the nearer first and the smaller of two as far: 5 7 4 9 2 1.
//   tick 3  Round 1, by (a + 1) % 5: 3 1 6 8 gives 4 2 2 4, so 1 6 3 8: first and last 18.
//   tick 4  Round 2, by (2a + 2) % 5: 1 6 3 8 gives 4 4 3 3, so 3 8 1 6: 36.
//   tick 5  Round 3, by (3a + 3) % 5: 3 8 1 6 gives 2 2 1 1, so 1 6 3 8: 18. It awaits Median, which waits.
//   tick 6  Median sorts its copy by (a + 3) % 10: 1 6 3 8 gives 4 9 6 1, so 8 1 3 6, and gives the third: 3.
//
// Beside it, each once it has waited: Groom's Edit of the lead mate sorts its kit 4 1 3 2 by twice how far each is
// from 3 (its hp of 30 by 10): 2 4 0 2, so 3 4 2 1. Muster adds the mates' hp, 60, and awaits Survey, which sorts
// the words by their length behind "w!", fig pear apple, and its own 5 2 8 1 by (7a + 3) % 5 with as much added to
// each: 3 2 4 0, so 1 2 5 8.
//
// On this machine: the view starts Stack in frame 1; local tasks go on as a frame ends, so in frame 2 the desk has
// seen 2 frames and the pile 4 1 3 2 goes by (a + 1 + 2) % 4: 3 0 2 1, so 1 2 3 4.

#include <stdint.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;
static purr_devices devices;
static purr_entity squad_entity;

static Squad squad(void)
{
    return purr_get_Squad(&world, squad_entity);
}

static int32_t int_at(const purr_heaps *heap, const purr_list list, const int at)
{
    if (at < 0 || at >= purr_list_count(list)) return -1;
    return *(const int32_t *)purr_list_read(heap, list, at, sizeof(int32_t));
}

// A list of ints as the digits of one number, the first the highest: 9 5 3 1 is 9531
static int32_t digits(const purr_heaps *heap, const purr_list list)
{
    int32_t n = 0;
    for (int i = 0; i < purr_list_count(list); i++) n = n * 10 + int_at(heap, list, i);
    return n;
}

static void frame(void)
{
    purr_local_frame_time(&local, 0.25f);
#ifdef PURR_HAS_VIEW_CORRECTIONS
    purr_local_age_views(&local, 0.25f, 0.075f);
#endif
    purr_views_begin(&views, &devices);
    purr_frame(&world, NULL, 1, &world, NULL, 1.0f, &local, &views);
}

PURR_TEST(a_task_sorts_with_a_comparison_before_and_after_its_waits)
{
    purr_world_init(&world, 1.0f / 30.0f);
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Squad(&world, e)) squad_entity = e;
    }
    purr_world_tick(&world); // Tick 0
    PURR_CHECK(squad().stage == 0 && digits(&world.heap, squad().ranks) == 5391);

    purr_world_tick(&world); // Tick 1: the first step, where the system starts it
    PURR_CHECK(squad().stage == 1 && squad().first == 9 && digits(&world.heap, squad().ranks) == 9531);
    PURR_CHECK(squad().nearest == 0 && world.Board.heard == 0 && digits(&world.heap, world.Board.numbers) == 927451);
    PURR_CHECK(squad().lowest == 1 && squad().mustered == 0 && squad().surveyed == 0);

    purr_world_tick(&world); // Tick 2: once it has waited, and the handler's task
    const Squad s = squad();
    PURR_CHECK(s.stage == 2 && s.nearest == 3168);
    const purr_str names = purr_text_read(&world.heap, s.names);
    PURR_CHECK(names.bytes == 20 && memcmp(names.ptr, "bob dee ann cid eve ", 20) == 0);
    PURR_REQUIRE(purr_list_count(s.mates) == 3);
    for (int i = 0; i < 3; i++) {
        const purr_entity mate = *(const purr_entity *)purr_list_read(&world.heap, s.mates, i, sizeof(purr_entity));
        PURR_CHECK(purr_get_Mate(&world, mate).hp == 10 * (i + 1));
    }
    PURR_CHECK(world.Board.heard == 1 && digits(&world.heap, world.Board.numbers) == 574921);
    // The handler's next roll after its sort, which rolled as it compared 7 and 5, as far from 6: a number of the
    // generator's, not one by hand, which the web's run gives too
    PURR_CHECK(world.Board.rolled == 1554);
    PURR_CHECK(purr_list_count(s.rounds) == 0);

    purr_world_tick(&world); // Tick 3
    PURR_CHECK(purr_list_count(squad().rounds) == 1 && int_at(&world.heap, squad().rounds, 0) == 18);
    purr_world_tick(&world); // Tick 4
    PURR_CHECK(purr_list_count(squad().rounds) == 2 && int_at(&world.heap, squad().rounds, 1) == 36);
    purr_world_tick(&world); // Tick 5
    PURR_CHECK(purr_list_count(squad().rounds) == 3 && int_at(&world.heap, squad().rounds, 2) == 18);
    PURR_CHECK(int_at(&world.heap, squad().rounds, 0) == 18 && int_at(&world.heap, squad().rounds, 1) == 36 && squad().stage == 2);

    for (int i = 0; i < 4; i++) purr_world_tick(&world); // The awaited function's sort, and the end
    PURR_CHECK(squad().median == 3 && squad().stage == 3);
    PURR_CHECK(world.purr_tasks_function_Drill.count == 0 && world.Board.heard == 1);
    PURR_CHECK(digits(&world.heap, squad().ranks) == 9531 && digits(&world.heap, world.Board.numbers) == 574921);
    // The sort in an Edit's block, the one before a sure wait, and the awaited function's that can fail
    PURR_CHECK(digits(&world.heap, purr_get_Mate(&world, squad().lead).kit) == 3421);
    PURR_CHECK(squad().lowest == 1 && squad().mustered == 60 && squad().surveyed == 1258);
    PURR_REQUIRE(purr_list_count(squad().words) == 3);
    static const char *const words[] = {"fig", "pear", "apple"};
    for (int i = 0; i < 3; i++) {
        const purr_text word = *(const purr_text *)purr_list_read(&world.heap, squad().words, i, sizeof(purr_text));
        const purr_str text = purr_text_read(&world.heap, word);
        PURR_CHECK(text.bytes == (int32_t)strlen(words[i]) && memcmp(text.ptr, words[i], strlen(words[i])) == 0);
    }
    PURR_CHECK(world.purr_tasks_function_Muster.count == 0 && world.purr_tasks_function_Groom.count == 0);
    purr_world_free(&world);
}

PURR_TEST(a_local_task_sorts_with_a_comparison)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_local_init(&local);
    purr_world_tick(&world);
    frame();
    PURR_CHECK(local.Desk.frames == 1 && local.Desk.shown == 0 && purr_list_count(local.Desk.pile) == 0);
    frame();
    PURR_CHECK(local.Desk.frames == 2 && local.Desk.shown == 1 && digits(&local.heap, local.Desk.pile) == 1234);
    frame();
    PURR_CHECK(local.Desk.shown == 1 && digits(&local.heap, local.Desk.pile) == 1234);
    purr_local_free(&local);
    purr_world_free(&world);
}
