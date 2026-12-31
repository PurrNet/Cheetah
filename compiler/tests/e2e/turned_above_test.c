// A system that turns its entities by world.ParentFlips(this) runs across threads though one of them is under another
// (turned_above.purr). What it does is one thread's, tick by tick, and what each arm was told is what the scales above
// it said as Mirror left them.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_TURNED_ABOVE_THREADS
#include "purr/platform.h"
#endif

#define TICKS 12

// A pool that's one thread saying it has eight: a round runs its work as thread 1 first, which takes every task there
// is, and then as the caller's.
static uint32_t rounds;

static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    rounds++;
    work(context, 1);
    work(context, 0);
}

static bool same_bytes(const purr_world *a, const purr_world *b)
{
    const uint32_t size = purr_world_pack(a, NULL, 0);
    if (!size || purr_world_pack(b, NULL, 0) != size) return false;
    uint8_t *x = malloc(size), *y = malloc(size);
    const bool same = x && y && purr_world_pack(a, x, size) == size && purr_world_pack(b, y, size) == size && memcmp(x, y, size) == 0;
    free(x);
    free(y);
    return same;
}

static purr_entity arm_at(const purr_world *w, const int32_t i)
{
    const purr_entity *e = purr_list_read(&w->heap, w->Rig.arms, i, sizeof(purr_entity));
    return e ? *e : (purr_entity){0};
}

// Every arm was told of the scales above it, and turned about its y by that: the other way where an odd number of the
// other two axes is flipped. `jobs`: NULL for one thread
static void arms_turn(const purr_jobs *jobs)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    const int32_t count = purr_list_count(world.Rig.arms);
    PURR_REQUIRE(count == 1600);
    int told[2] = {0}, changed = 0;
    static float last[1600];
    for (int tick = 0; tick < TICKS; tick++) {
        static purr_quaternion before[1600];
        for (int32_t i = 0; i < count; i++) before[i] = purr_get_Transform(&world, arm_at(&world, i)).localRotation;
        if (jobs) purr_world_tick_on(&world, jobs);
        else purr_world_tick(&world);
        purr_float3 above = {1, 1, 1};
        for (int32_t i = 0; i < count; i++) {
            if (i % 4 == 0) above = (purr_float3){1, 1, 1};
            const Transform now = purr_get_Transform(&world, arm_at(&world, i));
            const purr_float3 flips = purr_get_Arm(&world, arm_at(&world, i)).flips;
            PURR_CHECK(flips.x == above.x && flips.y == above.y && flips.z == above.z);
            // How far it went about its own y (each turn is y * 0.25, y at 1 by its loop's end)
            const purr_quaternion by = purr_mul_q(purr_inverse_q(before[i]), now.localRotation);
            const float way = above.x * above.z;
            PURR_CHECK(by.value.y * way > 0.1240f && by.value.y * way < 0.1250f && by.value.w > 0.9920f);
            told[way < 0]++;
            changed += tick && way != last[i];
            last[i] = way;
            above.x *= now.localScale.x < 0 ? -1.0f : 1.0f;
            above.y *= now.localScale.y < 0 ? -1.0f : 1.0f;
            above.z *= now.localScale.z < 0 ? -1.0f : 1.0f;
        }
    }
    PURR_CHECK(told[0] > 4000 && told[1] > 4000 && changed > 2000); // Both ways, and changing as the match runs
    purr_world_free(&world);
}

PURR_TEST(turned_above_arms_turn_as_what_is_above_has_them)
{
    arms_turn(NULL);
}

PURR_TEST(turned_above_runs_across_threads)
{
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    rounds = 0;
    arms_turn(&fake);
    PURR_CHECK(rounds >= TICKS);
    printf("    %u rounds in %d ticks\n", rounds, TICKS);
}

static void same_on(const purr_jobs *jobs)
{
    static purr_world one, many, kept;
    purr_world_init(&one, 1.0f);
    purr_world_init(&many, 1.0f);
    for (int i = 0; i < TICKS; i++) {
        purr_world_copy(&kept, &many); // Its pages are shared every tick, as a session's are
        purr_world_tick(&one);
        purr_world_tick_on(&many, jobs);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many) && same_bytes(&one, &many));
    }
    purr_world_free(&kept);
    purr_world_free(&many);
    purr_world_free(&one);
}

PURR_TEST(turned_above_on_threads_is_one_threads)
{
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    same_on(&fake);
}

#ifdef PURR_TURNED_ABOVE_THREADS
PURR_TEST(turned_above_on_the_pool_is_one_threads)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    for (int attempt = 0; attempt < 4; attempt++) same_on(pool);
    arms_turn(pool);
}
#endif
