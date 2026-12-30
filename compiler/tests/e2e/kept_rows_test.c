#include "game.h"
#include "purr_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef PURR_KEPT_THREADS
#include "purr/platform.h"
#endif

// kept_rows.purr: cached functions that go through a query's rows. The game checks each result beside a loop that
// works it out anew. The tests change the rows, copy the worlds and set them back, and check that the results were
// kept where nothing changed (PURR_INDEX_STATS): without that, every one would pass with nothing kept at all.

extern uint64_t purr_kept_stats[2];
enum { GIVEN, KEPT };
static uint64_t was[2];

static void from_here(void)
{
    memcpy(was, purr_kept_stats, sizeof was);
}

static uint64_t since(const int what)
{
    return purr_kept_stats[what] - was[what];
}

#define ASKERS 64u
#define FUNCTIONS 5u // Each asked once by Look and once by every asker
#define FORMS 2u     // ...in a form of the function each: a system that runs once a tick has its own

static void tick_on(purr_world *w, const purr_jobs *jobs)
{
    if (jobs) purr_world_tick_on(w, jobs);
    else purr_world_tick(w);
    if (w->Probe.wrong) printf("    tick %d: %d wrong\n", (int)w->Time.tick, w->Probe.wrong);
    PURR_REQUIRE(w->Probe.wrong == 0);
}

static void tick(purr_world *w)
{
    tick_on(w, NULL);
}

static void quiet(purr_world *w)
{
    memset(&w->Orders, 0, sizeof w->Orders);
}

static void start(purr_world *w)
{
    purr_world_init(w, 1.0f / 60.0f);
    quiet(w);
    w->Orders.spawn = 900;
    w->Orders.rare = 5;
    tick(w);
    w->Orders.spawn = 0;
    tick(w);
    quiet(w);
    tick(w);
    tick(w);
}

// Each kind of change alone, some together, and ticks where nothing happens
static void busy(purr_world *w, const int t)
{
    quiet(w);
    w->Orders.phase = t % 5;
    switch (t % 12) {
    case 0: w->Orders.spawn = 40; break;
    case 1: w->Orders.destroy = 11; break;
    case 2: w->Orders.hurt = 400; break;
    case 3: w->Orders.give = 9; break;
    case 4: w->Orders.rare = 6; break;
    case 5: w->Orders.turns = 1; break;
    case 7: w->Orders.spawn = 25; w->Orders.destroy = 7; w->Orders.give = 5; w->Orders.rare = 8; break;
    case 8: w->Orders.turns = 1; w->Orders.hurt = 6; break;
    default: break;
    }
}

PURR_TEST(kept_while_nothing_changes)
{
    purr_world w = {0};
    start(&w);
    PURR_CHECK(w.Probe.asked > 0 && w.Probe.elements > 1800);
    from_here();
    for (int i = 0; i < 5; i++) tick(&w);
    PURR_CHECK(since(KEPT) == 0); // Not one worked out again
    PURR_CHECK(since(GIVEN) == 5u * FUNCTIONS * (ASKERS + 1u));
    // hp is read by two of the five, and by neither list
    w.Orders.hurt = 300;
    from_here();
    tick(&w);
    PURR_CHECK(since(KEPT) == 2u * FORMS && since(GIVEN) == FUNCTIONS * (ASKERS + 1u) - 2u * FORMS);
    quiet(&w);
    from_here();
    tick(&w);
    PURR_CHECK(since(KEPT) == 0u);
    // An owner is read by one
    w.Orders.give = 9;
    from_here();
    tick(&w);
    PURR_CHECK(since(KEPT) == 1u * FORMS);
    purr_world_free(&w);
}

PURR_TEST(kept_through_every_change)
{
    purr_world w = {0};
    start(&w);
    from_here();
    for (int t = 0; t < 120; t++) {
        busy(&w, t);
        tick(&w);
    }
    PURR_CHECK(since(GIVEN) > 120u * ASKERS * FUNCTIONS && since(KEPT) > 200u);
    // Past what a site keeps in one run of the tick, it goes on right
    quiet(&w);
    w.Orders.turns = 2;
    from_here();
    tick(&w);
    PURR_CHECK(since(KEPT) <= 8u * FUNCTIONS * FORMS);
    // Every unit gone: empty lists are kept like any other
    quiet(&w);
    w.Orders.destroy = 1;
    tick(&w);
    quiet(&w);
    tick(&w);
    from_here();
    tick(&w);
    PURR_CHECK(since(KEPT) == 0u && since(GIVEN) == FUNCTIONS * (ASKERS + 1u));
    purr_world_free(&w);
}

PURR_TEST(kept_by_copies_of_a_world)
{
    purr_world a = {0}, b = {0}, saved = {0};
    start(&a);
    // A copy starts with its source's results, and makes none
    purr_world_copy(&b, &a);
    from_here();
    tick(&b);
    PURR_CHECK(since(KEPT) == 0u && since(GIVEN) == FUNCTIONS * (ASKERS + 1u));
    tick(&a);
    PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&b));
    // They part: neither gets the other's
    for (int t = 0; t < 24; t++) {
        busy(&a, t);
        busy(&b, t * 5 + 3);
        if (t % 2) tick(&a);
        tick(&b);
        if (!(t % 2)) tick(&a);
    }
    // Set back and run again as a rollback does, some ticks with other orders in between
    for (int t = 0; t < 40; t++) {
        purr_world_copy(&saved, &a);
        busy(&a, t * 7 + 1);
        tick(&a);
        quiet(&a);
        tick(&a);
        purr_world_copy(&a, &saved);
        busy(&a, t);
        tick(&a);
        const uint64_t hash = purr_world_hash(&a);
        purr_world_copy(&a, &saved);
        busy(&a, t);
        tick(&a);
        PURR_REQUIRE(purr_world_hash(&a) == hash);
    }
    // The source freed first, then the copy runs on what it holds
    purr_world_copy(&b, &a);
    purr_world_free(&a);
    quiet(&b);
    tick(&b);
    tick(&b);
    // ...and through bytes, which carry no results
    const uint32_t size = purr_world_pack(&b, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes && purr_world_pack(&b, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&saved, bytes, size));
    free(bytes);
    for (int t = 0; t < 12; t++) {
        busy(&b, t);
        busy(&saved, t);
        tick(&b);
        tick(&saved);
        PURR_REQUIRE(purr_world_hash(&b) == purr_world_hash(&saved));
    }
    purr_world_free(&b);
    purr_world_free(&saved);
}

#ifdef PURR_KEPT_THREADS
PURR_TEST(kept_on_threads_as_on_one)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2) {
        printf("    one core: nothing to compare\n");
        return;
    }
    purr_world one = {0}, many[2] = {0};
    int on = 0;
    start(&one);
    start(&many[0]);
    for (int t = 0; t < 150; t++) {
        if (t % 3 == 0) {
            purr_world_copy(&many[!on], &many[on]);
            on = !on;
        }
        busy(&one, t);
        busy(&many[on], t);
        tick(&one);
        tick_on(&many[on], pool);
        PURR_REQUIRE(purr_world_hash(&one) == purr_world_hash(&many[on]));
    }
    purr_world_free(&one);
    purr_world_free(&many[0]);
    purr_world_free(&many[1]);
}
#endif
