// What tasks cost a tick (task_costs.purr), printed, and the counts that don't depend on the machine checked: how
// many times the match's handles' collector went through the handles, and how many slots it looked at, where they
// are kept in a list and nothing that can free one happens. Each
// shape runs twice, the second time with the handles gone through every tick as they were before the collector
// knew when (purr_task_sweep_every), and the two worlds' hashes are the same tick for tick. And how many rows' causes
// were worked out where rows may start a task. Times are the least tick of a
// run on one thread, said and not checked, as they are the machine's.

#include <stdio.h>

#include "game.h"
#include "purr/time.h"
#include "purr_test.h"

extern uint64_t purr_task_sweeps, purr_task_swept; // The generated collector's, with PURR_TASKS_COUNTS
extern bool purr_task_sweep_every;
extern uint64_t purr_causal_entities; // How many times a row's cause was worked out, with PURR_TASKS_COUNTS

#define COUNT 10000
#define WARM 4
#define TICKS 200

static purr_world world;

typedef struct run {
    uint64_t sweeps, swept, causes;
    double least_us;
    uint64_t hashes[TICKS];
} run;

static void measure(const int shape, const bool every, run *out)
{
    purr_world_init(&world, 1.0f);
    world.Costs.shape = shape;
    world.Costs.count = COUNT;
    purr_task_sweep_every = every;
    for (int i = 0; i < WARM; i++) purr_world_tick(&world);
    purr_task_sweeps = purr_task_swept = purr_causal_entities = 0;
    uint64_t least = UINT64_MAX;
    for (int i = 0; i < TICKS; i++) {
        const uint64_t began = purr_time_now_ns();
        purr_world_tick(&world);
        const uint64_t took = purr_time_now_ns() - began;
        if (took < least) least = took;
        out->hashes[i] = purr_world_hash(&world);
    }
    out->sweeps = purr_task_sweeps;
    out->swept = purr_task_swept;
    out->causes = purr_causal_entities;
    out->least_us = (double)least / 1000.0;
    purr_task_sweep_every = false;
    purr_world_free(&world);
}

static void shape_line(const char *name, const run *r)
{
    printf("    %s, %d: %llu sweeps of the handles in %d ticks, %llu slots looked at; the least tick %.1f us\n", name, COUNT,
           (unsigned long long)r->sweeps, TICKS, (unsigned long long)r->swept, r->least_us);
}

static bool same_hashes(const run *a, const run *b)
{
    for (int i = 0; i < TICKS; i++) {
        if (a->hashes[i] != b->hashes[i]) return false;
    }
    return true;
}

static run kept, every;

// Handles kept, nothing that can free one done: no sweep after the tick that kept them
static void kept_shape(const int shape, const char *name)
{
    measure(shape, false, &kept);
    measure(shape, true, &every);
    shape_line(name, &kept);
    shape_line("...and gone through every tick", &every);
    PURR_CHECK(kept.sweeps == 0 && kept.swept == 0);
    PURR_CHECK(every.sweeps == TICKS && every.swept == (uint64_t)TICKS * COUNT);
    PURR_CHECK(same_hashes(&kept, &every));
}

PURR_TEST(task_costs_kept_waiting)
{
    kept_shape(1, "kept waiting");
}

PURR_TEST(task_costs_kept_each)
{
    kept_shape(2, "kept each");
}

// A system whose rows may start a task and don't, against the same system with the start taken out: no row's cause
// is worked out (two hashes of its entity, where a start or a spawn is reached). And where one row in a hundred
// starts its task once, a hundred are.
static run sparked;

PURR_TEST(task_costs_starter)
{
    measure(3, false, &kept);
    measure(4, false, &every);
    measure(5, false, &sparked);
    printf("    starter, %d rows that may start a task: %llu rows' causes worked out in %d ticks; the least tick %.1f us\n",
           COUNT, (unsigned long long)kept.causes, TICKS, kept.least_us);
    printf("    counter, %d rows with the start taken out: the least tick %.1f us\n", COUNT, every.least_us);
    printf("    sparker, %d rows of which one in a hundred starts its task once: %llu rows' causes worked out\n", COUNT,
           (unsigned long long)sparked.causes);
    PURR_CHECK(kept.sweeps == 0 && every.sweeps == 0);
    PURR_CHECK(kept.causes == 0 && every.causes == 0);
    PURR_CHECK(sparked.causes == COUNT / 100);
}
