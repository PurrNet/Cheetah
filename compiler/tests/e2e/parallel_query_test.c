// A parallel loop over a query's rows gives what the foreach that does the
// same gives: the same rows, and the events its steps send in the same order,
// on one thread and on the pool's (parallel_query.purr).

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_PARALLEL_QUERY_THREADS
#include "purr/platform.h"
#endif

// A pool that's one thread saying it has two: a round runs its work on
// thread 1 first, which takes every task there is, and then on the caller's.
static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (*(uint32_t *)self)++;
    work(context, 1);
    work(context, 0);
}

static int32_t at(const purr_world *w, const purr_list l, const int32_t i)
{
    const int32_t *v = purr_list_read(&w->heap, l, i, sizeof(int32_t));
    return v ? *v : -1;
}

static float sum_at(const purr_world *w, const int32_t i)
{
    const float *v = purr_list_read(&w->heap, w->Log.sums, i, sizeof(float));
    return v ? *v : -1.0f;
}

static bool same_list(const purr_world *w, const purr_list a, const purr_list b)
{
    if (purr_list_count(a) != purr_list_count(b)) return false;
    for (int32_t i = 0; i < purr_list_count(a); i++) {
        if (at(w, a, i) != at(w, b, i)) return false;
    }
    return true;
}

// The rows the foreach and both loops go through: fighters (i % 3 != 2),
// not benched (i % 5 != 0), past the guard (i % 7 != 3, x * 2 <= 5900)
static int32_t expected(void)
{
    int32_t n = 0;
    for (int32_t i = 0; i < 6000; i++) n += i % 3 != 2 && i % 5 != 0 && i % 7 != 3 && i <= 5900;
    return n;
}

static void check_log(const purr_world *w)
{
    const int32_t n = expected();
    PURR_CHECK(purr_list_count(w->Log.serial) == n);
    PURR_CHECK(same_list(w, w->Log.serial, w->Log.atOnce));
    PURR_CHECK(same_list(w, w->Log.serial, w->Log.handled));
    PURR_CHECK(purr_list_count(w->Log.hitSerial) == n);
    PURR_CHECK(same_list(w, w->Log.hitSerial, w->Log.hitParallel));
    PURR_CHECK(same_list(w, w->Log.serial, w->Log.hitSerial)); // Each row's Hit went to its own entity
    PURR_CHECK(purr_list_count(w->Log.sums) == 3 * n);
    bool sums = true;
    for (int32_t i = 0; i < n; i++) sums &= sum_at(w, i) == sum_at(w, n + i) && sum_at(w, i) == sum_at(w, 2 * n + i);
    PURR_CHECK(sums);
}

PURR_TEST(parallel_query_loop_sends_in_its_foreach_order)
{
    static purr_world one, two;
    purr_world_init(&one, 1.0f);
    purr_world_init(&two, 1.0f);
    uint32_t rounds = 0;
    const purr_jobs fake = {&rounds, 2u, second_first, NULL, NULL, NULL, NULL, NULL, false, NULL, NULL, NULL};
    for (int i = 0; i < 3; i++) {
        purr_world_tick(&one);
        purr_world_tick_on(&two, &fake);
    }
    check_log(&one);
    check_log(&two);
    PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&two));
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&two);
    purr_world_free(&one);
}

#ifdef PURR_PARALLEL_QUERY_THREADS
PURR_TEST(parallel_query_loop_on_the_pool_matches_one_thread)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    static purr_world one, many;
    for (int attempt = 0; attempt < 5; attempt++) {
        purr_world_init(&one, 1.0f);
        purr_world_init(&many, 1.0f);
        for (int i = 0; i < 3; i++) {
            purr_world_tick(&one);
            purr_world_tick_on(&many, pool);
            PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
        }
        check_log(&many);
        PURR_CHECK(same_list(&many, many.Log.serial, one.Log.serial));
        purr_world_free(&many);
        purr_world_free(&one);
    }
}
#endif
