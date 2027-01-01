#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_OBJECTS_THREADS
#include "purr/platform.h"
#endif

static uint32_t rounds;
static void last_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    rounds++;
    for (uint32_t thread = 4u; thread--;) work(context, thread);
}

// A tick, and a frame half of the way to it
static void next(const purr_jobs *jobs, const char *label, const int32_t first, const int32_t second)
{
    static purr_world was, now;
    static purr_local local;
    static purr_views views;
    if (!label) {
        purr_local_free(&local);
        purr_world_free(&was);
        purr_world_free(&now);
        return;
    }
    if (first == 1) {
        purr_world_init(&now, 1.0f / 30.0f);
        purr_local_init(&local);
        purr_world_tick(&now);
    }
    purr_world_copy(&was, &now);
    purr_world_tick(&now);
    const uint64_t hash = purr_world_hash(&now);
    const purr_jobs *const were = purr_loops_enter(jobs);
    purr_frame(&now, &was, 0.5f, &now, &was, 0.25f, &local, &views);
    purr_loops_leave(were);
    PURR_CHECK(purr_world_hash(&now) == hash);
    const Seen *const seen = &local.Seen;
    purr_text_use(NULL, &local.heap);
    PURR_CHECK(purr_str_eq(purr_text_view(seen->label), purr_str_from_cstr(label)));
    PURR_CHECK(purr_str_eq(purr_text_view(seen->sure), purr_str_from_cstr(label)));
    purr_text_use(NULL, NULL);
    PURR_CHECK(seen->first == first && seen->second == second && seen->same == 1111);
    const int32_t sum = (int32_t)strlen(label) * 1000000 + first * 1000 + second * 10 + 2;
    PURR_CHECK(seen->least == sum && seen->most == sum);
}

static void run(const purr_jobs *jobs)
{
    next(jobs, "1:2", 1, 2);
    next(jobs, "2:3", 2, 3);
    next(jobs, "3:70", 3, 70); // From one object to another
    next(jobs, "70:5", 70, 5);
    next(jobs, "5:6", 5, 6);
    next(jobs, NULL, 0, 0);
}

PURR_TEST(objects_glide_with_words)
{
    PURR_CHECK(sizeof(((Rider *)0)->plain) > sizeof(((Rider *)0)->stored)); // The one has its value in it
    const purr_jobs fake = {.threads = 4u, .run = last_first};
    rounds = 0;
    run(&fake);
    PURR_CHECK(rounds == 5u && !purr_glides);
}

#ifdef PURR_OBJECTS_THREADS
PURR_TEST(objects_glide_with_words_on_the_pool)
{
    const purr_jobs *pool = purr_platform_jobs();
    for (int attempt = 0; pool && attempt < 20; attempt++) run(pool);
}
#endif
