#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"

#ifndef EXPECTED_ROUNDS
#define EXPECTED_ROUNDS 1u
#endif
#ifndef EXPECTED_TOTAL
#define EXPECTED_TOTAL 1999000
#endif

// A pool may run entirely on its caller when no worker joins. Count entering
// it, so the test checks the scheduling decision without depending on timing
// or on the machine having more than one core.
static void count_round(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (*(uint32_t *)self)++;
    work(context, 0);
}

PURR_TEST(parallel_unknown_inner_work_uses_the_pool)
{
    purr_world one = {0}, many = {0};
    purr_world_init(&one, 1.0f);
    one.Pairs.count = 2000;
    purr_world_tick(&one); // Set up before checking the cost of an ordinary tick.
    purr_world_copy(&many, &one);

    uint32_t rounds = 0;
    const purr_jobs jobs = {&rounds, 2u, count_round, NULL, NULL, NULL, NULL, NULL, false, NULL, NULL, NULL};
    purr_world_tick(&one);
    purr_world_tick_on(&many, &jobs);
    PURR_CHECK(rounds == EXPECTED_ROUNDS);
    PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
    const purr_int2 *last = purr_list_read(&many.heap, many.Pairs.values, 1999, sizeof(purr_int2));
    PURR_REQUIRE(last);
    PURR_CHECK(last->x == 1999 && last->y == EXPECTED_TOTAL);
    purr_world_free(&many);
    purr_world_free(&one);
}
