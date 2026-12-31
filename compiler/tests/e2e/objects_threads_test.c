// Systems that change their entities' own objects give what one thread does, whether their rows go on threads or, with an
// object two entities have, one after another (objects_threads.purr).

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_OBJECTS_THREADS
#include "purr/platform.h"
#endif

// A pool that's one thread saying it has eight: the second takes every task there is, and then the caller
static uint32_t rounds;

static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    rounds++;
    purr_store *const stores = purr_active_stores;
    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH], *const local = purr_world_heaps[PURR_IN_LOCAL];
    purr_stores_use(NULL); // What another thread has before it's handed anything
    purr_text_use(NULL, NULL);
    const purr_jobs *const were = purr_loops_enter(NULL);
    work(context, 1);
    purr_loops_leave(were);
    purr_stores_use(stores);
    purr_text_use(match, local);
    work(context, 0);
}

enum { TICKS = 16 };

// What Tell says after each tick: of unit 7 and then of unit 507, their hp, how often it was above 0 as their row ran, how
// often it wasn't, and their list's count
typedef char both[64];

static void model(both *said)
{
    int hp[2] = {40 + 7 % 7, 40 + 507 % 7}, early[2] = {0, 0}, late[2] = {0, 0}, log[2] = {0, 0};
    bool one = false; // They have the same one: [0]'s
    for (int t = 1; t <= TICKS; t++) {
        for (int i = 0; i < 2; i++) {
            const int at = one ? 0 : i;
            if (log[at] < 12) log[at]++;
        }
        for (int i = 0; i < 2; i++) {
            const int at = one ? 0 : i;
            if (hp[at] <= 0) late[i]++;
            else {
                hp[at]--;
                early[i]++;
            }
        }
        if (t == 6) {
            one = true;
            hp[0] = 9;
            log[0] = 0;
        }
        if (t == 12) {
            one = false;
            hp[1] = 30;
            log[1] = 0;
        }
        const int other = one ? 0 : 1;
        snprintf(said[t], sizeof said[t], "%d %d %d %d %d %d %d %d ", hp[0], early[0], late[0], log[0], hp[other], early[1], late[1], log[other]);
    }
}

static uint32_t twice(const purr_world *w)
{
    uint32_t count = 0;
    for (size_t i = 0; i < sizeof w->purr_stores / sizeof w->purr_stores[0]; i++) count += w->purr_stores[i].twice;
    return count;
}

static void compare(const purr_jobs *jobs, const bool beside)
{
    static purr_world one, many, was;
    both said[TICKS + 1];
    model(said);
    purr_world_init(&one, 1.0f);
    purr_world_init(&many, 1.0f);
    for (int t = 1; t <= TICKS; t++) {
        if (beside) purr_world_copy(&was, &many); // A tick kept to go back to: its pages are others' from here on
        const uint64_t before = beside ? purr_world_hash(&was) : 0;
        purr_world_tick(&one);
        purr_world_tick_on(&many, jobs);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
        PURR_CHECK(many.Match.apart == 0 && one.Match.all == many.Match.all && one.Match.low == many.Match.low);
        PURR_CHECK((twice(&many) != 0) == (t >= 6 && t < 12) && twice(&one) == twice(&many));
        if (!purr_str_eq(purr_text_view(many.Match.said), purr_str_from_cstr(said[t]))) {
            const purr_str is = purr_text_view(many.Match.said);
            printf("    tick %d: %.*s, not %s\n", t, (int)is.bytes, is.ptr, said[t]);
            PURR_CHECK(false);
        }
        if (!beside) continue;
        PURR_CHECK(purr_world_hash(&was) == before); // ...and it's still what it was
        purr_world_tick_on(&was, jobs);              // Played again from there, it's the same
        PURR_CHECK(purr_world_hash(&was) == purr_world_hash(&many));
        purr_world_free(&was);
    }
    purr_world_free(&many);
    purr_world_free(&one);
}

PURR_TEST(objects_on_threads_are_one_threads)
{
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    rounds = 0;
    compare(&fake, false);
    PURR_CHECK(rounds >= TICKS); // Every tick was worth threads
    compare(&fake, true);
    PURR_CHECK(purr_scratch_mark() == 0);
}

#ifdef PURR_OBJECTS_THREADS
PURR_TEST(objects_on_the_pool_are_one_threads)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    for (int attempt = 0; attempt < 4; attempt++) {
        compare(pool, false);
        compare(pool, true);
    }
}
#endif
