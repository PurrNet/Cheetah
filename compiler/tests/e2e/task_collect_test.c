// The match's handles' collector runs only after a tick that can have left it something to free.
// task_collect.purr keeps finished tasks' handles, and each way one
// stops being kept is done in a tick of its own, three ticks in which nothing happens between: each frees its slot
// in that tick, and the ticks between sweep nothing. Run with PURR_TASKS_CHECK set too (CMakeLists.txt), where a
// tick the collector skips is swept all the same and the program stops if that frees something. The whole run is
// made again with the handles gone through every tick, as before (purr_task_sweep_every), and the two worlds'
// hashes and slots are the same tick for tick.

#include <string.h>

#include "game.h"
#include "purr_test.h"

extern uint64_t purr_task_sweeps, purr_task_swept; // The generated collector's, with PURR_TASKS_COUNTS
extern bool purr_task_sweep_every;

#define ACTS 8
#define QUIET 3
#define TICKS (6 + ACTS * (QUIET + 1) + 40)
#define MOST_SLOTS 16

static purr_world world;

typedef struct run {
    uint64_t hashes[TICKS];
    int32_t counts[TICKS];
    purr_match_task_slot slots[TICKS][MOST_SLOTS];
    int live[TICKS];
    uint64_t sweeps[TICKS];
} run;

static run flagged, every;

static int live_slots(void)
{
    int live = 0;
    const int32_t count = purr_list_count(world.purr_match_task_slots.slots);
    for (int32_t i = 0; i < count; i++) {
        const purr_match_task_slot *slot = purr_list_at(world.purr_match_task_slots.slots, i, sizeof *slot);
        if (slot->id) live++;
    }
    return live;
}

static void record(run *r, const int at)
{
    r->hashes[at] = purr_world_hash(&world);
    const int32_t count = purr_list_count(world.purr_match_task_slots.slots);
    r->counts[at] = count;
    memset(r->slots[at], 0, sizeof r->slots[at]);
    for (int32_t i = 0; i < count && i < MOST_SLOTS; i++) {
        r->slots[at][i] = *(const purr_match_task_slot *)purr_list_at(world.purr_match_task_slots.slots, i, sizeof r->slots[at][i]);
    }
    r->live[at] = live_slots();
    r->sweeps[at] = purr_task_sweeps;
}

// The script: six ticks for the quick tasks to finish, then each act after three ticks of nothing, then the keeper's
// end with nothing done
static void script(run *r, const bool sweep_every)
{
    purr_world_init(&world, 1.0f);
    purr_task_sweep_every = sweep_every;
    purr_task_sweeps = purr_task_swept = 0;
    int at = 0;
    for (int i = 0; i < 6; i++, at++) {
        purr_world_tick(&world);
        record(r, at);
    }
    for (int act = 1; act <= ACTS; act++) {
        for (int i = 0; i < QUIET; i++, at++) {
            purr_world_tick(&world);
            record(r, at);
        }
        world.Held.act = act;
        purr_world_tick(&world);
        record(r, at++);
    }
    while (at < TICKS) {
        purr_world_tick(&world);
        record(r, at++);
    }
    purr_task_sweep_every = false;
    purr_world_free(&world);
}

PURR_TEST(task_collect_frees_each_way_in_its_own_tick)
{
    script(&flagged, false);
    // After the quick tasks finished: nine slots kept, eight the host lets go, the keeper's own
    const int kept = flagged.live[5];
    PURR_CHECK(kept == 9);
    int at = 6;
    for (int act = 1; act <= ACTS; act++) {
        for (int i = 0; i < QUIET; i++, at++) {
            // A tick of nothing: no sweep, and nothing freed
            PURR_CHECK(flagged.sweeps[at] == flagged.sweeps[at - 1]);
            PURR_CHECK(flagged.live[at] == kept - (act - 1));
        }
        // The act's tick: its slot is freed in it
        PURR_CHECK(flagged.sweeps[at] > flagged.sweeps[at - 1]);
        PURR_CHECK(flagged.live[at] == kept - act);
        at++;
    }
    // The keeper ended of itself, and its slot went with it
    PURR_CHECK(flagged.live[TICKS - 1] == 0);
    PURR_CHECK(flagged.sweeps[TICKS - 1] == flagged.sweeps[TICKS - 2]);
}

PURR_TEST(task_collect_same_as_every_tick)
{
    script(&flagged, false);
    script(&every, true);
    for (int at = 0; at < TICKS; at++) {
        PURR_CHECK(flagged.hashes[at] == every.hashes[at]);
        PURR_CHECK(flagged.counts[at] == every.counts[at]);
        PURR_CHECK(flagged.counts[at] <= MOST_SLOTS);
        PURR_CHECK(memcmp(flagged.slots[at], every.slots[at], sizeof flagged.slots[at]) == 0);
    }
    PURR_CHECK(every.sweeps[TICKS - 1] == TICKS);
    PURR_CHECK(flagged.sweeps[TICKS - 1] < TICKS / 4);
}
