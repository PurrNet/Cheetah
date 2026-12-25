// An entity's tasks, counted and ended (task_owner.purr). What the log must hold, by the tick it is written in; a
// tick's systems come first, then its handlers, then the tasks that go on in it, in the order they started, then the
// handlers of what those tasks sent. Every unit's tasks take a step at each tick's end from tick 2 on. `u` is a
// unit's number: a system's lines are written unit by unit in the order the world keeps the units in, which the
// test reads from the first of them (units()).
//
//   tick 0   no entity: none to count                                              9300
//   tick 1   each unit starts Burn, Burn, Chill and counts them where it stands:   1u03, 2u02, 3u01
//            they wait already
//   tick 2   unit 1's Burns ended by the system: none, and its Chill is left       4100, 4201
//            unit 4's Chill cancelled through its handle: it's counted no more     4300, 4402
//            (then it starts the task that awaits a Burn of unit 3's)
//   tick 3   unit 2 starts Self, which counts itself with the three, is the one    7504, 7601, 6802
//            Self and leaves itself out of the Burns; and Quit, which ends itself  7700, 7804
//            and is one no longer; then the system counts four
//            unit 4 has the task that awaits unit 3's Burn, started by its code,   4501, 4603
//            and its two Burns
//            the handler ends unit 1's Chill: none are left                        5100
//   tick 4   the function ends all of unit 2's                                     6000
//            Purge, after unit 3's Burns and Chill went on: unit 5 has five, and   6905
//            Purge is none of them; unit 3 has four with itself, one of them a     7004, 7101
//            Purge; it ends them all and none are left, itself neither; the Burn   7200, 7301, 7400
//            it starts then is one, and it's no Purge. It ends where it next waits
//   tick 5   Flare sends Spent, heard after the tasks: unit 5 has five, then none  9405, 9500
//   tick 5   (unit 1 starts Reap, which is unit 1's)
//   tick 6   what each unit has: unit 1 Reap, unit 3 the Burn that Purge started,  8u0n
//            unit 4 its two Burns. The Burn ended with its entity's tasks reads    9001, 9100, 9201
//            as cancelled, the task that awaited it went no further, and unit 4's
//            Chill is cancelled too. Then the tasks: Reap ends unit 4's, and none  6600
//            are left
//   tick 7   Reap goes on: it was none of the ones it ended                        6701
//   tick 8   the steps each unit's tasks took: Burn's and Chill's                  11ubb, 12ucc
//
// The wick's tasks write no line: what they did is in Tally's numbers, said where the first test reads them.
//
// Steps: unit 1's Burns none and its Chill one (tick 2); unit 2's two ticks (2 and 3), so 4 and 2; unit 3's three
// ticks (2 to 4), 6 and 3, and the Burn Purge started two more; unit 4's Burns five ticks (2 to 6, where Reap ends
// them once they have gone on), 10, and its Chill none; unit 5's four ticks (2 to 5), 8 and 4.
#include "game.h"
#include "purr_test.h"
#include <stdlib.h>
#include <string.h>

enum { TICKS = 9, UNITS = 5, LOGGED = 57 };
static int32_t expected[LOGGED];
// How many of them are written by the end of each tick
static const int32_t by_tick[TICKS] = {1, 16, 20, 28, 35, 37, 46, 47, 57};

static int32_t logged(const purr_world *w, const int32_t i)
{
    return *(const int32_t *)purr_list_read(&w->heap, w->Tally.log, (uint32_t)i, sizeof(int32_t));
}

// Works out `expected` for the order the world keeps the units in, read from what tick 1's system wrote first for
// each. False when that is not each unit once.
static bool units(void)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    purr_world_tick(&w);
    purr_world_tick(&w);
    int32_t order[UNITS] = {0};
    bool seen[UNITS + 1] = {false};
    bool each_once = purr_list_count(w.Tally.log) == by_tick[1];
    for (int i = 0; each_once && i < UNITS; i++) {
        const int32_t unit = logged(&w, 1 + i * 3) / 100 - 10;
        each_once = unit >= 1 && unit <= UNITS && !seen[unit];
        if (each_once) seen[order[i] = unit] = true;
    }
    purr_world_free(&w);
    if (!each_once) return false;
    static const int32_t has[UNITS + 1] = {0, 1, 0, 1, 2, 0};        // At tick 6
    static const int32_t burned[UNITS + 1] = {0, 0, 4, 8, 10, 8};    // By tick 8
    static const int32_t chilled[UNITS + 1] = {0, 1, 2, 3, 0, 4};
    int n = 0;
    expected[n++] = 9300;
    for (int i = 0; i < UNITS; i++) {
        const int32_t u = order[i];
        expected[n++] = (10 + u) * 100 + 3;
        expected[n++] = (20 + u) * 100 + 2;
        expected[n++] = (30 + u) * 100 + 1;
    }
    for (int i = 0; i < UNITS; i++) {
        if (order[i] == 1) {
            expected[n++] = 4100;
            expected[n++] = 4201;
        } else if (order[i] == 4) {
            expected[n++] = 4300;
            expected[n++] = 4402;
        }
    }
    static const int32_t one_by_one[] = {7504, 7601, 6802, 7700, 7804, 4501, 4603, 5100,  // Tick 3
                                         6000, 6905, 7004, 7101, 7200, 7301, 7400,        // Tick 4
                                         9405, 9500};                                     // Tick 5
    for (int i = 0; i < (int)(sizeof one_by_one / sizeof *one_by_one); i++) expected[n++] = one_by_one[i];
    for (int i = 0; i < UNITS; i++) expected[n++] = (80 + order[i]) * 100 + has[order[i]];
    expected[n++] = 9001;
    expected[n++] = 9100;
    expected[n++] = 9201;
    expected[n++] = 6600; // Tick 6's tasks
    expected[n++] = 6701; // Tick 7's
    for (int i = 0; i < UNITS; i++) {
        const int32_t u = order[i];
        expected[n++] = (110 + u) * 100 + burned[u];
        expected[n++] = (120 + u) * 100 + chilled[u];
    }
    return n == LOGGED;
}

// Which of the wick's Glows took each step, in the order they were taken, by a tick's end (Tally.trail): each pass
// in the order they started, whatever rows they are in. The third is in row 0 from tick 3's end, before the second
static int32_t trail(const int tick)
{
    static const int32_t steps[] = {1, 2,    // Tick 3: the first and the second
                                    2,       // 4
                                    2, 3, 4, // 5: the third's first step, and the fourth's
                                    2, 4,    // 6: the third was cancelled
                                    2, 4,    // 7
                                    2, 4};   // 8
    static const int by[TICKS] = {0, 0, 0, 2, 3, 6, 8, 10, 12};
    int32_t t = 0;
    for (int i = 0; i < by[tick]; i++) t = (t * 5 + steps[i]) % 100000007;
    return t;
}

static bool log_is(const purr_world *w, const int tick)
{
    if (purr_list_count(w->Tally.log) != by_tick[tick] || w->Tally.trail != trail(tick)) return false;
    for (int32_t i = 0; i < by_tick[tick]; i++) {
        if (logged(w, i) != expected[i]) return false;
    }
    return true;
}

PURR_TEST(task_owner_counts_and_ends_an_entitys_tasks)
{
    PURR_REQUIRE(units());
    purr_world w = {0};
    purr_world_init(&w, 1.0f);
    const uint64_t made = purr_waits_made;
    for (int tick = 0; tick < TICKS; tick++) {
        purr_world_tick(&w);
        PURR_CHECK(purr_list_count(w.Tally.log) == by_tick[tick]);
        for (int32_t i = tick ? by_tick[tick - 1] : 0; i < by_tick[tick] && i < purr_list_count(w.Tally.log); i++) {
            PURR_CHECK(logged(&w, i) == expected[i]);
        }
        PURR_CHECK(w.Tally.trail == trail(tick));
        const uint32_t burns = w.purr_tasks_function_Burn.count, chills = w.purr_tasks_function_Chill.count;
        const uint32_t glows = w.purr_tasks_function_Glow.count;
        switch (tick) {
        case 1:
            PURR_CHECK(burns == 10 && chills == 5 && w.purr_tasks_function_Purge.count == 1);
            break;
        case 2: // The ended ones' rows are gone by the tick's end
            PURR_CHECK(burns == 8 && chills == 4 && w.purr_tasks_function_Waiter.count == 1);
            // The wick's Snip counted unit 5's five where it started, itself none of them; its Smoulder ran to its
            // first wait
            PURR_CHECK(w.Tally.others == 5 && w.Tally.lit == 1 && glows == 3);
            PURR_CHECK(w.purr_tasks_function_Ember.count == 1);
            break;
        case 3: // Quit never waited: it has no row. Self does
            PURR_CHECK(burns == 8 && chills == 3);
            PURR_CHECK(w.purr_tasks_function_Self.count == 1 && w.purr_tasks_function_Quit.count == 0);
            // The wick's first Glow took its step and is gone, the second took one, the Smoulder one
            PURR_CHECK(glows == 2 && w.Tally.glowed == 11 && w.Tally.smouldered == 1);
            // The Ember cancelled itself inside what its wait asked, after the last place its step asks whether
            // it was cancelled: the pass found it cancelled when the step was done, and its row left in this pass
            PURR_CHECK(w.purr_tasks_function_Ember.count == 0);
            break;
        case 4: // Unit 2's and unit 3's are gone, Purge with them, and the Burn it started waits
            PURR_CHECK(burns == 5 && chills == 1);
            PURR_CHECK(w.purr_tasks_function_Self.count == 0 && w.purr_tasks_function_Purge.count == 0);
            // Snip, started before the Smoulder, ended it in the pass both were due in: it took no step there
            PURR_CHECK(w.Tally.snipped == 1 && w.Tally.smouldered == 1 && w.Tally.lit == 1);
            PURR_CHECK(w.purr_tasks_function_Smoulder.count == 0 && glows == 3 && w.Tally.glowed == 21);
            PURR_CHECK(w.Tally.pulsed == 1 && w.Tally.heeded == 0);
            PURR_CHECK(w.Tally.spun == 1 && w.purr_tasks_function_Spin.count == 1);
            break;
        case 5: // Unit 5's were ended after the tick's tasks: their rows are there, ended, until the next tick's
            PURR_CHECK(burns == 5 && chills == 1);
            PURR_CHECK(w.purr_tasks_function_Hold.count == 1 && w.purr_tasks_function_Flare.count == 1);
            // The task that awaited the Burn Purge ended was looked at in the pass after, and went no further
            PURR_CHECK(w.purr_tasks_function_Waiter.count == 0);
            // Snip was no Smoulder: it went on. The Pulse ended in this pass, and Heed, which awaits it and started
            // before it, got past it in the same pass. The third Glow took its first step from the row it moved to
            PURR_CHECK(w.Tally.snipped == 11 && w.Tally.pulsed == 2 && w.Tally.heeded == 5);
            PURR_CHECK(glows == 3 && w.Tally.glowed == 1131);
            // Cut, which started before the Spin, cancelled it through its handle in the pass both were due in:
            // the Spin took no step there, and ended in that pass
            PURR_CHECK(w.Tally.cut == 1 && w.Tally.spun == 1);
            PURR_CHECK(w.purr_tasks_function_Spin.count == 0 && w.purr_tasks_function_Cut.count == 0);
            break;
        case 6: // Unit 4's Burns were ended as the tick's tasks went on, by another entity's task
            PURR_CHECK(burns == 0 && chills == 0 && w.purr_tasks_function_Reap.count == 1);
            PURR_CHECK(w.purr_tasks_function_Hold.count == 0 && w.purr_tasks_function_Flare.count == 0);
            // The third Glow, cancelled through its handle, ended in this tick's pass, where it had moved to
            PURR_CHECK(glows == 2 && w.Tally.glowed == 2141);
            break;
        case 7:
            PURR_CHECK(burns == 0 && w.purr_tasks_function_Reap.count == 0);
            break;
        default: break;
        }
    }
    PURR_CHECK(w.Tally.awaited == 0);
    // The wick's Glows: one step, six, one, and the fourth four
    PURR_CHECK(w.Tally.glowed == 4161 && w.purr_tasks_function_Glow.count == 2);
    PURR_CHECK(w.Tally.smouldered == 1 && w.Tally.lit == 1 && w.Tally.snipped == 11 && w.Tally.heeded == 5);
    PURR_CHECK(w.Tally.spun == 1 && w.Tally.cut == 1 && w.Tally.embers == 0);
    // Where the world's tasks wait was never worked out from their tables again: a task ended with its entity's,
    // through its handle or with its entity closes the handle kept to it there, so the handles' collector finds
    // none dead (it would have everything worked out again, by a look at every task)
    PURR_CHECK(purr_waits_made == made);
    purr_world_free(&w);
}

// A world copied or packed at any tick, with tasks that were ended in it and ones that wait, goes on as the one it
// was taken from: what was ended is ended in the copy, a row that ended after the tick's tasks with it
PURR_TEST(task_owner_ended_tasks_are_the_worlds_like_the_rest)
{
    PURR_REQUIRE(units());
    for (int at = 0; at < TICKS; at++) {
        static purr_world w, copy, packed;
        purr_world_init(&w, 1.0f);
        for (int tick = 0; tick < at; tick++) purr_world_tick(&w);
        purr_world_copy(&copy, &w);
        const uint32_t size = purr_world_pack(&w, NULL, 0);
        uint8_t *bytes = malloc(size);
        PURR_REQUIRE(bytes && purr_world_pack(&w, bytes, size) == size);
        PURR_REQUIRE(purr_world_unpack(&packed, bytes, size));
        PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&w));
        PURR_CHECK(purr_world_hash(&packed) == purr_world_hash(&w));
        // ...and packed again it's the same bytes
        uint8_t *again = malloc(size);
        PURR_CHECK(again && purr_world_pack(&packed, NULL, 0) == size);
        PURR_CHECK(purr_world_pack(&packed, again, size) == size && memcmp(again, bytes, size) == 0);
        free(again);
        free(bytes);
        for (int tick = at; tick < TICKS; tick++) {
            purr_world_tick(&w);
            purr_world_tick(&copy);
            purr_world_tick(&packed);
            PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&w));
            PURR_CHECK(purr_world_hash(&packed) == purr_world_hash(&w));
            PURR_CHECK(log_is(&w, tick) && log_is(&copy, tick) && log_is(&packed, tick));
        }
        purr_world_free(&packed);
        purr_world_free(&copy);
        purr_world_free(&w);
    }
}

// What an ended task's frame held goes back to the heap where it is ended: tasks that hold text, started and ended
// tick after tick (by Task.CancelAll, through a handle, with their entity), leave the heap no larger
PURR_TEST(task_owner_ended_tasks_give_back_what_their_frames_held)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    for (int tick = 0; tick < 16; tick++) purr_world_tick(&w);
    PURR_CHECK(w.purr_tasks_function_Hold.count == 1 && w.purr_tasks_function_Keep.count == 1);
    PURR_CHECK(w.purr_tasks_function_Linger.count == 1); // The newest Mayfly's: the one before went with its entity
    const uint64_t used = purr_heaps_used(&w.heap);
    const uint64_t made = purr_waits_made;
    for (int tick = 16; tick < 200; tick++) purr_world_tick(&w);
    PURR_CHECK(purr_waits_made == made); // Nothing was worked out from the tables again
    PURR_CHECK(w.purr_tasks_function_Hold.count == 1 && w.purr_tasks_function_Keep.count == 1);
    PURR_CHECK(w.purr_tasks_function_Linger.count == 1);
    PURR_CHECK(purr_heaps_used(&w.heap) == used);
    // A task that ended with its entity reads as cancelled through a handle kept to it, tick after tick
    PURR_CHECK(w.Tally.landed >= 180);
    // Every other Shed, the ones started at ticks 10 to 198, ended its entity's Sheds with the text it held made
    // longer after (6 long), and none went on past its next wait
    PURR_CHECK(w.Tally.shed == 95 * 6 && w.purr_tasks_function_Shed.count == 0);
    purr_world_free(&w);
}

// A world set back to a snapshot goes the same way again: the tasks ended since are the snapshot's, waiting
PURR_TEST(task_owner_set_back_goes_the_same_way)
{
    PURR_REQUIRE(units());
    static purr_world w, snapshot;
    purr_world_init(&w, 1.0f);
    const uint64_t made = purr_waits_made;
    for (int tick = 0; tick < 2; tick++) purr_world_tick(&w);
    purr_world_copy(&snapshot, &w);
    uint64_t hashes[TICKS] = {0};
    for (int tick = 2; tick < TICKS; tick++) {
        purr_world_tick(&w);
        hashes[tick] = purr_world_hash(&w);
    }
    PURR_CHECK(log_is(&w, TICKS - 1));
    for (int round = 0; round < 2; round++) {
        purr_world_copy(&w, &snapshot);
        PURR_CHECK(log_is(&w, 1));
        PURR_CHECK(w.purr_tasks_function_Burn.count == 10);
        for (int tick = 2; tick < TICKS; tick++) {
            purr_world_tick(&w);
            PURR_CHECK(purr_world_hash(&w) == hashes[tick]);
            PURR_CHECK(log_is(&w, tick));
        }
    }
    // A snapshot has where its tasks wait as its world had it, and a world set back has the snapshot's: neither
    // looked at every task row to find out again
    PURR_CHECK(purr_waits_made == made);
    purr_world_free(&snapshot);
    purr_world_free(&w);
}
