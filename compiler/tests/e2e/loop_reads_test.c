#include "game.h"
#include "purr_test.h"

#include <stdio.h>
#ifdef PURR_LOOP_THREADS
#include "purr/platform.h"
#endif

// loop_reads.purr: what a loop over a cached list reads once for many rows is what each row would read. The game compares
// each with its plain loop. loop_reads_codegen.cmake checks which loops read once: without it all would pass with none

// None, one, about as many as a task keeps, more than that, and fewer again
static const int counts[] = {0, 1, 5, 63, 64, 65, 200, 64, 2, 0, 40};
enum { COUNTS = sizeof counts / sizeof *counts, TICKS = 4 };

static void tick_on(purr_world *w, const int count, const purr_jobs *jobs)
{
    w->Orders.runners = count;
    if (jobs) purr_world_tick_on(w, jobs);
    else purr_world_tick(w);
    if (w->Probe.wrong) printf("    %d to go through: %d of %d wrong\n", count, w->Probe.wrong, w->Probe.checked);
    PURR_REQUIRE(w->Probe.wrong == 0);
}

PURR_TEST(read_once_as_read_by_each)
{
    purr_world w = {0}, saved = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < COUNTS * TICKS; i++) {
        tick_on(&w, counts[i / TICKS], NULL);
        if (i % 5) continue;
        purr_world_copy(&saved, &w); // Set back and run again, as a rollback does
        tick_on(&w, counts[(i + 7) % COUNTS], NULL);
        purr_world_copy(&w, &saved);
    }
    PURR_CHECK(w.Probe.checked == COUNTS * TICKS * 1500);
    purr_world_free(&w);
    purr_world_free(&saved);
}

#ifdef PURR_LOOP_THREADS
PURR_TEST(read_once_on_threads_as_on_one)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2) {
        printf("    one core: nothing to compare\n");
        return;
    }
    purr_world one = {0}, many = {0};
    purr_world_init(&one, 1.0f / 60.0f);
    purr_world_init(&many, 1.0f / 60.0f);
    for (int i = 0; i < COUNTS * TICKS; i++) {
        tick_on(&one, counts[i / TICKS], NULL);
        tick_on(&many, counts[i / TICKS], pool);
        PURR_REQUIRE(purr_world_hash(&one) == purr_world_hash(&many));
    }
    purr_world_free(&one);
    purr_world_free(&many);
}
#endif
