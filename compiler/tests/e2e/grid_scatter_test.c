// Parallel keyed grid-scatter e2e tests (grid_scatter.purr):
// Verifies bit-identical world hashes across 1, 2, and many threads AND exact
// cell-by-cell and chunk-count equivalence between every scattered grid and
// its serial-only twin.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/grid.h"
#include "purr/jobs.h"
#include "purr_test.h"

#ifdef PURR_GRID_SCATTER_THREADS
#include "purr/platform.h"
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <pthread.h>
#endif
#endif

// (grid_scatter.purr's NoScatterExtern)
int32_t ScatterNote(const int32_t v)
{
    return v;
}

static const purr_grid_shape g2_int = {sizeof(int32_t), 2u, {6u, 6u, 0u}};
static const purr_grid_shape g3_int = {sizeof(int32_t), 3u, {4u, 4u, 4u}};

static bool same_grid_2d(const purr_world *w, const purr_grid a, const purr_grid b)
{
    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);
    const purr_grid_dir *da = purr_grid_dir_of(a);
    const purr_grid_dir *db = purr_grid_dir_of(b);
    if (!da && !db) return true;
    if (!da || !db) return false;
    if (da->records != db->records) return false;
    for (int32_t y = -120; y <= 120; y++) {
        for (int32_t x = -140; x <= 140; x++) {
            const int32_t *va = purr_grid_peek(a, x, y, 0, &g2_int);
            const int32_t *vb = purr_grid_peek(b, x, y, 0, &g2_int);
            const int32_t xa = va ? *va : 0;
            const int32_t xb = vb ? *vb : 0;
            if (xa != xb) return false;
        }
    }
    return true;
}

static bool same_grid_3d(const purr_world *w, const purr_grid a, const purr_grid b)
{
    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);
    const purr_grid_dir *da = purr_grid_dir_of(a);
    const purr_grid_dir *db = purr_grid_dir_of(b);
    if (!da && !db) return true;
    if (!da || !db) return false;
    if (da->records != db->records) return false;
    for (int32_t y = -120; y <= 120; y += 3) {
        for (int32_t x = -140; x <= 140; x += 3) {
            for (int32_t z = 0; z < 8; z++) {
                const int32_t *va = purr_grid_peek(a, x, y, z, &g3_int);
                const int32_t *vb = purr_grid_peek(b, x, y, z, &g3_int);
                const int32_t xa = va ? *va : 0;
                const int32_t xb = vb ? *vb : 0;
                if (xa != xb) return false;
            }
        }
    }
    return true;
}

static void check_scat_matches_ser(const purr_world *w)
{
    PURR_CHECK(same_grid_2d(w, w->Scat.openCount, w->Ser.openCount));
    PURR_CHECK(same_grid_3d(w, w->Scat.openSlots, w->Ser.openSlots));
    PURR_CHECK(same_grid_2d(w, w->Scat.sizedCount, w->Ser.sizedCount));
    PURR_CHECK(same_grid_3d(w, w->Scat.sizedSlots, w->Ser.sizedSlots));
    PURR_CHECK(same_grid_2d(w, w->Scat.keptCount, w->Ser.keptCount));
    PURR_CHECK(same_grid_2d(w, w->Scat.keptSum, w->Ser.keptSum));
    PURR_CHECK(same_grid_2d(w, w->Scat.seen, w->Ser.seen));
    PURR_CHECK(same_grid_2d(w, w->Scat.delayed, w->Ser.delayed));
    PURR_CHECK(same_grid_2d(w, w->Scat.smallCount, w->Ser.smallCount));
    PURR_CHECK(same_grid_3d(w, w->Scat.smallSlots, w->Ser.smallSlots));
    // Verify non-trivial chunks exist across open, sized, kept, delayed, and small grids
    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);
    PURR_CHECK(purr_grid_dir_of(w->Scat.openCount) && purr_grid_dir_of(w->Scat.openCount)->records >= 4u);
    PURR_CHECK(purr_grid_dir_of(w->Scat.sizedCount) && purr_grid_dir_of(w->Scat.sizedCount)->records >= 1u);
    PURR_CHECK(purr_grid_dir_of(w->Scat.keptCount) && purr_grid_dir_of(w->Scat.keptCount)->records >= 4u);
    PURR_CHECK(purr_grid_dir_of(w->Scat.delayed) && purr_grid_dir_of(w->Scat.delayed)->records >= 1u);
    PURR_CHECK(purr_grid_dir_of(w->Scat.smallCount) && purr_grid_dir_of(w->Scat.smallCount)->records >= 1u);
}

// Single-threaded fake 2-thread pool that runs thread 1 first, then thread 0
static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (*(uint32_t *)self)++;
    work(context, 1u);
    work(context, 0u);
}

PURR_TEST(grid_scatter_matches_serial_and_fake_two_threads)
{
    static purr_world one, two;
    purr_world_init(&one, 1.0f / 60.0f);
    purr_world_init(&two, 1.0f / 60.0f);
    uint32_t rounds = 0;
    const purr_jobs fake = {&rounds, 2u, second_first, NULL, NULL, NULL, NULL, NULL, false, NULL, NULL, NULL};
    for (int t = 0; t < 5; t++) {
        purr_world_tick(&one);
        purr_world_tick_on(&two, &fake);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&two));
        check_scat_matches_ser(&one);
        check_scat_matches_ser(&two);
    }
#ifndef __wasm__ // The web's ticks need more work before they take threads
    PURR_CHECK(rounds > 0u);
#endif
    PURR_CHECK(one.NonScat.total == two.NonScat.total && one.NonScat.calls == two.NonScat.calls && one.NonScat.calls > 1500);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&two);
    purr_world_free(&one);
}

#ifdef PURR_GRID_SCATTER_THREADS

typedef struct two_pool {
#if defined(_WIN32)
    CRITICAL_SECTION mu;
    CONDITION_VARIABLE start_cv;
    CONDITION_VARIABLE done_cv;
    HANDLE worker;
#else
    pthread_mutex_t mu;
    pthread_cond_t start_cv;
    pthread_cond_t done_cv;
    pthread_t worker;
#endif
    uint64_t gen;
    bool active;
    bool stop;
    void (*fn)(void *, uint32_t);
    void *ctx;
} two_pool;

#if defined(_WIN32)
static DWORD WINAPI two_worker(LPVOID arg)
{
    two_pool *p = arg;
    uint64_t seen = 0;
    for (;;) {
        EnterCriticalSection(&p->mu);
        while (!p->stop && p->gen == seen) SleepConditionVariableCS(&p->start_cv, &p->mu, INFINITE);
        if (p->stop) { LeaveCriticalSection(&p->mu); return 0; }
        seen = p->gen;
        void (*fn)(void *, uint32_t) = p->fn;
        void *ctx = p->ctx;
        LeaveCriticalSection(&p->mu);
        fn(ctx, 1u);
        EnterCriticalSection(&p->mu);
        p->active = false;
        WakeConditionVariable(&p->done_cv);
        LeaveCriticalSection(&p->mu);
    }
}
static void two_run(void *self, void (*work)(void *, uint32_t), void *ctx)
{
    two_pool *p = self;
    EnterCriticalSection(&p->mu);
    p->fn = work;
    p->ctx = ctx;
    p->active = true;
    p->gen++;
    WakeConditionVariable(&p->start_cv);
    LeaveCriticalSection(&p->mu);
    work(ctx, 0u);
    EnterCriticalSection(&p->mu);
    while (p->active) SleepConditionVariableCS(&p->done_cv, &p->mu, INFINITE);
    LeaveCriticalSection(&p->mu);
}
static void two_init(two_pool *p)
{
    memset(p, 0, sizeof *p);
    InitializeCriticalSection(&p->mu);
    InitializeConditionVariable(&p->start_cv);
    InitializeConditionVariable(&p->done_cv);
    p->worker = CreateThread(NULL, 0, two_worker, p, 0, NULL);
}
static void two_free(two_pool *p)
{
    EnterCriticalSection(&p->mu);
    p->stop = true;
    WakeConditionVariable(&p->start_cv);
    LeaveCriticalSection(&p->mu);
    WaitForSingleObject(p->worker, INFINITE);
    CloseHandle(p->worker);
    DeleteCriticalSection(&p->mu);
}
#else
static void *two_worker(void *arg)
{
    two_pool *p = arg;
    uint64_t seen = 0;
    for (;;) {
        pthread_mutex_lock(&p->mu);
        while (!p->stop && p->gen == seen) pthread_cond_wait(&p->start_cv, &p->mu);
        if (p->stop) { pthread_mutex_unlock(&p->mu); return NULL; }
        seen = p->gen;
        void (*fn)(void *, uint32_t) = p->fn;
        void *ctx = p->ctx;
        pthread_mutex_unlock(&p->mu);
        fn(ctx, 1u);
        pthread_mutex_lock(&p->mu);
        p->active = false;
        pthread_cond_signal(&p->done_cv);
        pthread_mutex_unlock(&p->mu);
    }
}
static void two_run(void *self, void (*work)(void *, uint32_t), void *ctx)
{
    two_pool *p = self;
    pthread_mutex_lock(&p->mu);
    p->fn = work;
    p->ctx = ctx;
    p->active = true;
    p->gen++;
    pthread_cond_signal(&p->start_cv);
    pthread_mutex_unlock(&p->mu);
    work(ctx, 0u);
    pthread_mutex_lock(&p->mu);
    while (p->active) pthread_cond_wait(&p->done_cv, &p->mu);
    pthread_mutex_unlock(&p->mu);
}
static void two_init(two_pool *p)
{
    memset(p, 0, sizeof *p);
    pthread_mutex_init(&p->mu, NULL);
    pthread_cond_init(&p->start_cv, NULL);
    pthread_cond_init(&p->done_cv, NULL);
    pthread_create(&p->worker, NULL, two_worker, p);
}
static void two_free(two_pool *p)
{
    pthread_mutex_lock(&p->mu);
    p->stop = true;
    pthread_cond_signal(&p->start_cv);
    pthread_mutex_unlock(&p->mu);
    pthread_join(p->worker, NULL);
    pthread_mutex_destroy(&p->mu);
    pthread_cond_destroy(&p->start_cv);
    pthread_cond_destroy(&p->done_cv);
}
#endif

PURR_TEST(grid_scatter_matches_on_one_two_and_pool_threads)
{
    const purr_jobs *pool = purr_platform_jobs();
    two_pool tp;
    two_init(&tp);
    const purr_jobs two_jobs = {&tp, 2u, two_run, NULL, NULL, NULL, NULL, NULL, false, NULL, NULL, NULL};

    static purr_world one, two, many;
    for (int attempt = 0; attempt < 3; attempt++) {
        purr_world_init(&one, 1.0f / 60.0f);
        purr_world_init(&two, 1.0f / 60.0f);
        purr_world_init(&many, 1.0f / 60.0f);
        for (int t = 0; t < 5; t++) {
            purr_world_tick(&one);
            purr_world_tick_on(&two, &two_jobs);
            purr_world_tick_on(&many, pool && pool->threads > 1u ? pool : &two_jobs);
            const uint64_t h1 = purr_world_hash(&one);
            const uint64_t h2 = purr_world_hash(&two);
            const uint64_t hm = purr_world_hash(&many);
            PURR_CHECK(h1 == h2 && h1 == hm);
            check_scat_matches_ser(&two);
            check_scat_matches_ser(&many);
        }
        // Back to an earlier tick and on again, as a guess that was wrong goes: the copy shares the world's pages, and what
        // the loops then write in chunks it has too stays out of it
        static purr_world kept;
        purr_world_copy(&kept, &many);
        const uint64_t then = purr_world_hash(&kept);
        uint64_t after[2] = {0};
        for (int round = 0; round < 2; round++) {
            for (int t = 0; t < 3; t++) purr_world_tick_on(&many, pool && pool->threads > 1u ? pool : &two_jobs);
            after[round] = purr_world_hash(&many);
            check_scat_matches_ser(&many);
            PURR_CHECK(purr_world_hash(&kept) == then);
            check_scat_matches_ser(&kept);
            purr_world_copy(&many, &kept);
        }
        PURR_CHECK(after[0] == after[1] && after[0] != then);
        for (int t = 0; t < 3; t++) purr_world_tick(&one);
        PURR_CHECK(purr_world_hash(&one) == after[0]);
        purr_world_free(&kept);
        purr_world_free(&many);
        purr_world_free(&two);
        purr_world_free(&one);
    }
    two_free(&tp);
}
#endif
