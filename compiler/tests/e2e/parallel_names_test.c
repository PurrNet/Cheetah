// A parallel loop's steps read variables of their system named `rows`,
// `count`, `per`, `queues`, `loop` and `input` (parallel_names.purr): the
// program compiles, which it didn't while those were the names of members of
// the struct a loop's tasks are handed, and each step read its system's
// variable, not the loop's own number of that name.

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"

// A pool that's one thread saying it has two: a round runs its work on
// thread 1 first, which takes every step there is, and then on the caller's.
static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    work(context, 1);
    work(context, 0);
}

static int32_t int_at(const purr_world *w, const purr_list l, const int32_t i)
{
    const int32_t *v = purr_list_read(&w->heap, l, i, sizeof(int32_t));
    return v ? *v : -1;
}

static void check(const purr_jobs *jobs)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 3; i++) {
        if (jobs) purr_world_tick_on(&world, jobs);
        else purr_world_tick(&world);
    }
    const purr_world *w = &world;
    // Over a query: every third body, each tick it ran, in the rows' order: id * count + per + queues
    const int32_t heard = purr_list_read_count(&w->heap, w->Named.heard);
    PURR_CHECK(heard >= 100 && heard % 100 == 0);
    bool same = true;
    for (int32_t i = 0; i < 100 && i < heard; i++) same &= int_at(w, w->Named.heard, i) == i * 3 * 5 + 7 + 11;
    PURR_CHECK(same);
    // Over a list: i * loop + input + count
    same = purr_list_read_count(&w->heap, w->Named.values) == 200;
    for (int32_t i = 0; i < 200; i++) same &= int_at(w, w->Named.values, i) == i * 3 + 50 + 9;
    PURR_CHECK(same);
    // Over a copy of a list: every mass times input, and loop: 64 items of masses 1 to 5
    float masses = 0.0f;
    for (int32_t i = 0; i < 64; i++) masses += (1.0f + (float)(i % 5)) * 2.0f;
    same = purr_list_read_count(&w->heap, w->Named.items) == 64;
    for (int32_t i = 0; i < 64; i++) {
        const float *item = purr_list_read(&w->heap, w->Named.items, i, 2 * sizeof(float));
        same &= item && item[1] == masses + 0.5f;
    }
    PURR_CHECK(same);
    purr_world_free(&world);
}

PURR_TEST(parallel_steps_read_variables_named_as_their_tasks_members_were)
{
    const purr_jobs two = {.threads = 2u, .run = second_first};
    check(NULL);
    check(&two);
    // The grid's cells, the same on a pool as on one thread: x * loop + y * input + count
    static purr_world one, many;
    purr_world_init(&one, 1.0f);
    purr_world_init(&many, 1.0f);
    for (int i = 0; i < 3; i++) {
        purr_world_tick(&one);
        purr_world_tick_on(&many, &two);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
    }
    purr_world_free(&one);
    purr_world_free(&many);
}
