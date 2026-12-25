// What the match's time scale costs a tick (match_clock_costs.purr), printed: ten thousand waits of the match's own
// time against a look at the clock by each every tick, and ten thousand rows of a [FixedStep] system in a paused match
// against a question asked in each. Times are the least tick of a run on one thread, said and not checked, as they are
// the machine's; what each shape did is checked.
#include <stdio.h>

#include "game.h"
#include "purr/time.h"
#include "purr_test.h"

#define COUNT 10000
#define WARM 4
#define TICKS 200

static purr_world world;

static double measure(const int shape, const float scale)
{
    purr_world_init(&world, 1.0f / 50.0f);
    world.Costs.shape = shape;
    world.Costs.count = COUNT;
    world.Time_Scale.value = scale;
    for (int i = 0; i < WARM; i++) purr_world_tick(&world);
    uint64_t least = UINT64_MAX;
    for (int i = 0; i < TICKS; i++) {
        const uint64_t began = purr_time_now_ns();
        purr_world_tick(&world);
        const uint64_t took = purr_time_now_ns() - began;
        if (took < least) least = took;
    }
    return (double)least / 1000.0;
}

static uint32_t rows;
static int64_t added;

// How many rows the shape made, and what they counted between them
static void counted(void)
{
    rows = 0;
    added = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Waited(&world, e)) rows++, added += purr_get_Waited(&world, e).ends;
        if (purr_has_Stepped(&world, e)) rows++, added += purr_get_Stepped(&world, e).n;
        if (purr_has_Gated(&world, e)) rows++, added += purr_get_Gated(&world, e).n;
    }
    purr_world_free(&world);
}

PURR_TEST(match_clock_costs_waits)
{
    const double waiting = measure(1, 1);
    counted();
    PURR_CHECK(rows == COUNT && added == 0);
    const double polling = measure(2, 1);
    counted();
    PURR_CHECK(rows == COUNT && added == 0);
    const double slow = measure(1, 0.5f);
    counted();
    PURR_CHECK(rows == COUNT && added == 0);
    const double ends = measure(5, 1);
    counted();
    PURR_CHECK(rows == COUNT && added >= (int64_t)COUNT * TICKS);
    printf("    %d waits of the match's time, none over: the least tick %.1f us, at half speed %.1f us\n", COUNT, waiting, slow);
    printf("    ...each looking at the clock every tick: %.1f us\n", polling);
    printf("    ...each a tick long, begun again as it ends: %.1f us\n", ends);
}

PURR_TEST(match_clock_costs_a_pause)
{
    const double steps = measure(3, 0);
    counted();
    PURR_CHECK(rows == COUNT && added == 0);
    const double gated = measure(4, 0);
    counted();
    PURR_CHECK(rows == COUNT && added == 0);
    printf("    %d rows of a [FixedStep] system in a paused match: the least tick %.1f us\n", COUNT, steps);
    printf("    ...each asking for itself: %.1f us\n", gated);
    const double running = measure(3, 1);
    counted();
    PURR_CHECK(rows == COUNT && added >= (int64_t)COUNT * TICKS);
    printf("    ...and in one that runs: %.1f us\n", running);
}
