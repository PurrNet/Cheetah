#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"

#include <stdio.h>

static purr_world was, now;
static purr_local local;
static purr_views views;

// A pool that's one thread saying it has two: the second, which has been handed nothing, takes every task there is
static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    purr_store *const stores = purr_active_stores;
    const purr_store *const confirmed = purr_confirmed_stores;
    purr_gliding *const glides = purr_glides;
    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH], *const mine = purr_world_heaps[PURR_IN_LOCAL];
    purr_stores_use(NULL);
    purr_stores_use_confirmed(NULL);
    purr_glides = NULL;
    purr_text_use(NULL, NULL);
    const purr_jobs *const were = purr_loops_enter(NULL);
    work(context, 1);
    purr_loops_leave(were);
    purr_stores_use(stores);
    purr_stores_use_confirmed(confirmed);
    purr_glides = glides;
    purr_text_use(match, mine);
    work(context, 0);
}

static const purr_jobs pool = {.threads = 2, .run = second_first};

static void frame(const purr_world *previous, const float alpha, const purr_world *before, const float at)
{
    const purr_jobs *const were = purr_loops_enter(&pool);
    purr_frame(&now, previous, alpha, &now, before, at, &local, &views);
    purr_loops_leave(were);
    const float *const plain = (const float *)(const void *)&local.Seen.plain, *const stored = (const float *)(const void *)&local.Seen.stored;
    for (size_t i = 0; i < sizeof local.Seen.plain / sizeof *plain; i++) {
        if (plain[i] != stored[i]) printf("tick %d, %g of the way: number %d is %g, and %g stored\n", now.Time.tick, (double)alpha, (int)i, (double)plain[i], (double)stored[i]);
        PURR_CHECK(plain[i] == stored[i]);
    }
}

PURR_TEST(objects_glide_as_plain_values_do)
{
    PURR_CHECK(sizeof(PlainRider) > sizeof(StoredRider) * 3u); // The one has its parts in it
    purr_world_init(&now, 1.0f / 30.0f);
    purr_local_init(&local);
    purr_world_tick(&now);
    float before = 0.0f;
    for (int i = 0; i < 16; i++) {
        purr_world_copy(&was, &now);
        purr_world_tick(&now);
        const uint64_t hash = purr_world_hash(&now);
        frame(&was, 0.25f, &was, 0.5f);
        const float x = local.Seen.plain.x;
        if (i == 1) PURR_CHECK(x == before + 0.25f * (100.0f - before)); // Replaced, it's on its way from the one there was
        frame(&was, 0.75f, &was, 0.75f);
        frame(&was, 1.0f, &was, 1.0f);
        before = local.Seen.plain.x;
        frame(NULL, 1.0f, NULL, 1.0f);
        frame(&was, 0.5f, NULL, 1.0f);
        frame(&was, 0.0f, &was, 0.0f);
        PURR_CHECK(purr_world_hash(&now) == hash && !purr_glides);
    }
    purr_local_free(&local);
    purr_world_free(&was);
    purr_world_free(&now);
}
