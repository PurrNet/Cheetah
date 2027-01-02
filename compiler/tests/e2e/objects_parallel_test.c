#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr/store.h"
#include "purr/worker.h"
#include "purr_test.h"

// What another thread has before it's handed anything
static void elsewhere(void (*work)(void *context, uint32_t thread), void *context, void (*job)(void *context))
{
    purr_store *const stores = purr_active_stores;
    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH], *const local = purr_world_heaps[PURR_IN_LOCAL];
    purr_stores_use(NULL);
    purr_text_use(NULL, NULL);
    const purr_jobs *const were = purr_loops_enter(NULL);
    if (work) work(context, 1);
    else job(context);
    purr_loops_leave(were);
    purr_stores_use(stores);
    purr_text_use(match, local);
}

// A pool that's one thread saying it has two: the second takes every task there is, and then the caller
static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (*(uint32_t *)self)++;
    elsewhere(work, context, NULL);
    work(context, 0);
}

// ...and workers' jobs, each run where it's asked for
static uint32_t helped;
static void at_once(void *self, purr_background *job)
{
    (void)self;
    helped += job->helper;
    elsewhere(NULL, job->context, job->work);
    __atomic_store_n(&job->done, 1u, __ATOMIC_RELEASE);
}

static bool nothing_waits(void *self, const bool helpers_only)
{
    (void)self; (void)helpers_only;
    return false;
}

static const purr_jobs workers = {.threads = 2, .background = at_once, .help = nothing_waits};

static bool said(const purr_text text, const int *numbers, const int count)
{
    char want[4096];
    int at = 0;
    for (int i = 0; i < count; i++) at += snprintf(want + at, sizeof want - (size_t)at, "%d ", numbers[i]);
    if (purr_str_eq(purr_text_view(text), purr_str_from_cstr(want))) return true;
    const purr_str is = purr_text_view(text);
    printf("    said   %.*s\n    wanted %s\n", (int)is.bytes, is.ptr, want);
    return false;
}

static bool said_rows(const purr_text text, const int *hp, const int hits)
{
    char want[4096];
    int at = 0;
    for (int i = 0; i < 100; i++) at += snprintf(want + at, sizeof want - (size_t)at, "%d:%d ", hp[i], hits);
    if (purr_str_eq(purr_text_view(text), purr_str_from_cstr(want))) return true;
    const purr_str is = purr_text_view(text);
    printf("    said   %.*s\n    wanted %s\n", (int)is.bytes, is.ptr, want);
    return false;
}

static uint64_t play(const purr_jobs *tick, const purr_jobs *frame, const purr_jobs *work)
{
    static purr_world world;
    static purr_local local;
    static purr_views views;
    memset(&views, 0, sizeof views);
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    views.jobs = work;
    int hp[100], read[100] = {0}, got[100] = {0}, dots[100], nums[103], cells[16] = {0}, tiles[100], saw[100], mine[100];
    for (int i = 0; i < 100; i++) hp[i] = dots[i] = nums[i] = tiles[i] = mine[i] = i;
    cells[15] = 1;
    int count = 100;
    for (int t = 1; t < 9; t++) {
        if (tick) purr_world_tick_on(&world, tick);
        else purr_world_tick(&world);
        if (t > 1) {
            memcpy(read, hp, sizeof read);
            for (int i = 0; i < 100; i++) {
                hp[i] += 1;
                hp[0] += i;
                hp[i] += 2;
                got[i] = hp[i] + 2 * i;
            }
            for (int i = 0; i < 100; i++) tiles[i] = (i + t + 1) * 2 + i + t;
            for (int i = 0; i < 100; i++) hp[i % 10] += 1;
        }
        if (t == 3) {
            for (int i = 90; i >= 0; i -= 10) {
                dots[i + 4] = dots[i + 3]; // The one the place before it had as the loop started
                dots[i + 3] = 1000 + i + 3;
            }
            dots[0] = dots[5] = 77;
        }
        if (t == 4) {
            for (int i = 0; i < 100; i++) nums[i] = i * 2;
            for (int i = 0; i < 3; i++) nums[count++] = -(5 + 40 * i);
        }
        if (t == 5) {
            count = 50;
            for (int i = 0; i < 50; i++) nums[i] = i * 3;
        }
        hp[0] += 16;
        for (int i = 0; i < 16; i++) cells[i]++;
        purr_text_use(&world.heap, NULL);
        PURR_CHECK(world.Bag.filled == 300);
        PURR_CHECK(said_rows(world.Said.rows, hp, t - 1));
        PURR_CHECK(said(world.Said.read, read, 100));
        PURR_CHECK(said(world.Said.got, got, 100));
        PURR_CHECK(said(world.Said.dots, dots, 100));
        PURR_CHECK(said(world.Said.nums, nums, count));
        PURR_CHECK(said(world.Said.cells, cells, 16));
        PURR_CHECK(said(world.Said.tiles, tiles, 100));

        const uint64_t hash = purr_world_hash(&world);
        const purr_jobs *const were = purr_loops_enter(frame);
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        purr_loops_leave(were);
        PURR_CHECK(purr_world_hash(&world) == hash);
        for (int i = 0; i < 100; i++) {
            saw[i] = hp[i] + (i % 50 == 0);
            mine[i]++;
            mine[99]++;
        }
        purr_text_use(NULL, &local.heap);
        PURR_CHECK(said(local.Seen.saidSaw, saw, 100));
        PURR_CHECK(said(local.Seen.saidMine, mine, 100));
    }
    PURR_CHECK(local.Seen.finished);
    const int at = local.Seen.builtAt;
    int built[8];
    for (int i = 0; i < 8; i++) built[i] = (i + 2 * at) * 1000 + i + at + i + 1;
    PURR_CHECK(said(local.Seen.saidBuilt, built, 8));
    const uint64_t hash = purr_world_hash(&world);
    purr_local_free(&local);
    purr_world_free(&world);
    return hash;
}

PURR_TEST(objects_parallel)
{
    const uint64_t hash = play(NULL, NULL, NULL);
    uint32_t ticks = 0, frames = 0;
    const purr_jobs tick = {&ticks, 2u, second_first, NULL, NULL, NULL, NULL, NULL, false, NULL, NULL};
    const purr_jobs frame = {&frames, 2u, second_first, NULL, NULL, NULL, NULL, NULL, false, NULL, NULL};
    PURR_CHECK(play(&tick, &frame, &workers) == hash);
    PURR_CHECK(ticks > 0);
    PURR_CHECK(frames == 8); // The view's loop that only looks, and not the one that changes objects
    PURR_CHECK(helped == 1);  // ...and the worker's
}
