#include <inttypes.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

#ifdef PURR_WRITERS_THREADS
#include "purr/platform.h"
#endif

// writers_alongside.purr: Grow and Push change two fields of Body in place, side by side on the platform's pool,
// their ticks there however little they are (purr_test_parallel_work, compiler/tests/CMakeLists.txt), while the
// pages of Body.position, which both read, are held elsewhere as each tick starts. A task that took those lanes to
// write would copy them under the other: the thread
// sanitizer sees the table's page pointer written under a read, and the page given back while it's held shows here as
// a copy of the world that no longer hashes as it did, or a world that isn't the one a thread makes.

#define TICKS 24

static purr_world one;

// Hashes of one thread's world after each tick
static uint64_t ticked_alone[TICKS];

static void tick_alone(void)
{
    purr_world_init(&one, 1.0f / 60.0f);
    for (int t = 0; t < TICKS; t++) {
        purr_world_tick(&one);
        ticked_alone[t] = purr_world_hash(&one);
    }
    purr_world_free(&one);
}

#ifdef PURR_WRITERS_THREADS
// The platform's pool, its rounds counted: a test whose ticks never went to the threads fails
typedef struct counted_jobs {
    const purr_jobs *pool;
    uint32_t runs;
} counted_jobs;

static void counted_run(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    counted_jobs *counted = self;
    counted->runs++;
    counted->pool->run(counted->pool->self, work, context);
}

PURR_TEST(writers_alongside_on_threads_give_what_one_thread_gives)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2) {
        printf("    one core: nothing to compare\n");
        return;
    }
    counted_jobs counted = {.pool = pool};
    const purr_jobs jobs = {.self = &counted, .threads = pool->threads, .run = counted_run};
    tick_alone();
    purr_world many = {0};
    purr_world_init(&many, 1.0f / 60.0f);
    for (int t = 0; t < TICKS; t++) {
        purr_world_tick_on(&many, &jobs);
        const uint64_t hash = purr_world_hash(&many);
        if (hash != ticked_alone[t]) printf("    %u threads differ at tick %d\n", pool->threads, t);
        PURR_REQUIRE(hash == ticked_alone[t]);
    }
#ifdef WRITERS_INDEXED
    PURR_CHECK(many.purr_index_cache != NULL); // The loops' indexes, which hold position's pages from tick to tick
#endif
    PURR_CHECK(counted.runs > 0);
    purr_world_free(&many);
}

PURR_TEST(writers_alongside_leave_a_copy_kept_across_their_tick_as_it_was)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2) {
        printf("    one core: nothing to compare\n");
        return;
    }
    counted_jobs counted = {.pool = pool};
    const purr_jobs jobs = {.self = &counted, .threads = pool->threads, .run = counted_run};
    tick_alone();
    purr_world many = {0};
    purr_world_init(&many, 1.0f / 60.0f);
    purr_world_tick_on(&many, &jobs);
    PURR_REQUIRE(purr_world_hash(&many) == ticked_alone[0]);
    // A copy of the tick before kept across two ticks: every page of it shared as each starts
    purr_world kept[2] = {{0}, {0}};
    for (int t = 1; t < TICKS; t++) {
        purr_world *copy = &kept[t % 2];
        purr_world_copy(copy, &many);
        purr_world_tick_on(&many, &jobs);
        const uint64_t hash = purr_world_hash(&many);
        if (hash != ticked_alone[t]) printf("    %u threads beside a copy differ at tick %d\n", pool->threads, t);
        PURR_REQUIRE(hash == ticked_alone[t]);
        const uint64_t was = purr_world_hash(copy);
        if (was != ticked_alone[t - 1]) printf("    the copy kept across tick %d hashes as it didn't\n", t);
        PURR_REQUIRE(was == ticked_alone[t - 1]);
        // ...and the copy kept across the tick before that, still
        if (t >= 2) PURR_REQUIRE(purr_world_hash(&kept[(t - 1) % 2]) == ticked_alone[t - 2]);
    }
    PURR_CHECK(counted.runs > 0);
    purr_world_free(&kept[0]);
    purr_world_free(&kept[1]);
    purr_world_free(&many);
}
#endif

PURR_TEST(writers_alongside_tick_alone)
{
    tick_alone();
    PURR_CHECK(ticked_alone[TICKS - 1] != ticked_alone[0]);
}
