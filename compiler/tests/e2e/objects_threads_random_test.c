// Every program of objects_threads_random.mjs says what JavaScript says of it, and the match is the same after every tick
// whatever its rows ran on: one thread, a pool of two, three or eight, those again from a copy of the tick before, and a
// machine that took the match over as bytes.
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_OBJECTS_THREADS
#include "purr/platform.h"
#endif

// A pool that's one thread: each of its threads works in turn, from the last, so the first to come has what there is
static uint32_t rounds;

static void last_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    const uint32_t threads = ((const purr_jobs *)self)->threads;
    rounds++;
    purr_store *const stores = purr_active_stores;
    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH], *const local = purr_world_heaps[PURR_IN_LOCAL];
    for (uint32_t thread = threads; thread-- > 0;) {
        purr_stores_use(thread ? NULL : stores); // What another thread has before it's handed anything
        if (thread) purr_text_use(NULL, NULL);
        else purr_text_use(match, local);
        const purr_jobs *const were = thread ? purr_loops_enter(NULL) : NULL;
        work(context, thread);
        if (thread) purr_loops_leave(were);
    }
}

enum { TICKS = 8 };

static void compare(const purr_jobs *jobs, const char *what)
{
    static purr_world one, many, was, joined;
    static uint8_t bytes[1 << 25];
    purr_world_init(&one, 1.0f / 60.0f);
    purr_world_init(&many, 1.0f / 60.0f);
    for (int t = 1; t <= TICKS; t++) {
        purr_world_copy(&was, &many);
        const uint64_t before = purr_world_hash(&was);
        purr_world_tick(&one);
        purr_world_tick_on(&many, jobs);
        const uint64_t hash = purr_world_hash(&one);
        if (purr_world_hash(&many) != hash) printf("    tick %d on %s is another match\n", t, what);
        PURR_REQUIRE(purr_world_hash(&many) == hash);
        PURR_CHECK(purr_world_hash(&was) == before); // (What it wrote were pages of its own)
        const uint32_t size = purr_world_pack(&was, bytes, sizeof bytes);
        PURR_REQUIRE(size > 0 && size <= sizeof bytes && purr_world_unpack(&joined, bytes, size));
        purr_world_tick_on(&was, jobs);
        PURR_CHECK(purr_world_hash(&was) == hash);
        purr_world_tick_on(&joined, jobs);
        PURR_CHECK(purr_world_hash(&joined) == hash);
        purr_world_free(&joined);
        purr_world_free(&was);
    }
    PURR_CHECK(one.AllSaid.wrong == 0);
    PURR_CHECK(one.AllSaid.programs > 0 && one.AllSaid.right == one.AllSaid.programs * TICKS);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&many);
    purr_world_free(&one);
}

PURR_TEST(random_rows_are_the_same_on_any_number_of_threads)
{
    static const uint32_t threads[] = {2u, 3u, 8u};
    for (size_t i = 0; i < sizeof threads / sizeof *threads; i++) {
        purr_jobs fake = {.threads = threads[i], .run = last_first};
        fake.self = &fake;
        char what[32];
        snprintf(what, sizeof what, "%u threads", (unsigned)threads[i]);
        rounds = 0;
        compare(&fake, what);
        PURR_CHECK(rounds >= TICKS); // Every tick was worth threads
    }
}

#ifdef PURR_OBJECTS_THREADS
PURR_TEST(random_rows_are_the_same_on_the_pool)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    for (int attempt = 0; attempt < 2; attempt++) compare(pool, "the pool");
}
#endif
