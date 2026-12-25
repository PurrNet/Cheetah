#pragma once

// What the tests of games whose per-entity systems put statements off until
// their entities are done share (world_put_off*_test.c). A game is run on one
// thread, where those statements run in place, and on pools, where they run
// from a log: the worlds are the same tick by tick, beside a snapshot and after
// a rollback too. Each test is built twice: as the game ships, and with every
// system's rows in order as a debugger's build has them
// (PURR_PUT_OFF_IN_ORDER, purrc --split-plumbing), which logs nothing. Both
// print each tick's world as a line, and world_put_off_same.cmake checks the
// two builds' lines are the same: the rows' order is what the log must give.

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_PUT_OFF_THREADS
#include "purr/platform.h"
#endif

enum { PUT_OFF_TICKS = 8, PUT_OFF_KEPT_AT = 3, PUT_OFF_TICKS_ON_THREADS = PUT_OFF_TICKS + PUT_OFF_TICKS - PUT_OFF_KEPT_AT };

// The game's code logs through this one (the build names it for purr_gather_push), which counts the entries.
// The log it's handed is the one the row's code was handed, which its rows' function read of the thread once
// (purrc's gen_log_local): `put_off_strayed` counts each push handed anything but the log of the task that is
// running on the thread that pushes, and every test ends with none (put_off_held).
#undef purr_gather_push
void purr_gather_push(purr_gather *log, uint32_t tag, const void *entry, uint32_t size);
static atomic_uint put_off_logged, put_off_strayed;

void purr_put_off_push(purr_gather *log, const uint32_t tag, const void *entry, const uint32_t size)
{
    if (tag) atomic_fetch_add(&put_off_logged, 1u);
    if (!log || log != purr_task_gather) atomic_fetch_add(&put_off_strayed, 1u);
    purr_gather_push(log, tag, entry, size);
}

// ...and through this one where the log's run can be shared out by target (an entry whose targets are stored
// nowhere is counted too: its statement came to the log, which keeps none of it). What a game's code calls where
// no build names another is purr_gather_put_to, the header's own (purr/jobs.h).
void purr_put_off_push_to(purr_gather *log, const uint32_t tag, const void *entry, const uint32_t size, const uint32_t share)
{
    if (tag) atomic_fetch_add(&put_off_logged, 1u);
    if (!log || log != purr_task_gather) atomic_fetch_add(&put_off_strayed, 1u);
    purr_gather_put_to(log, tag, entry, size, share);
}

// The game's code asks through this one whether a system's logs' run is shared out this tick: how often it was,
// how often it stayed in order on one thread, and what each system that asked this tick was told, in the order
// they asked. `put_off_weight` is what an entry counts for against what purrc reckoned it: 1 as a game ships, and
// PUT_OFF_ALWAYS to have every log that can be shared out shared, however few its entries (only which threads
// run what depends on it).
#undef purr_gather_shared
bool purr_gather_shared(purr_gather_run *run, uint32_t entry_cost);
enum { PUT_OFF_ASKS = 16, PUT_OFF_ALWAYS = 1000000 };
static atomic_uint put_off_shared, put_off_kept, put_off_asked;
static bool put_off_said[PUT_OFF_ASKS];
static uint32_t put_off_weight = 1u;

bool purr_put_off_shared(purr_gather_run *run, const uint32_t entry_cost)
{
    const uint64_t cost = (uint64_t)entry_cost * put_off_weight;
    const bool shared = purr_gather_shared(run, cost > UINT32_MAX ? UINT32_MAX : (uint32_t)cost);
    atomic_fetch_add(shared ? &put_off_shared : &put_off_kept, 1u);
    const uint32_t at = atomic_fetch_add(&put_off_asked, 1u);
    if (at < PUT_OFF_ASKS) put_off_said[at] = shared;
    return shared;
}

// Pools of one thread: one that says it has eight (or two) and runs a round's work as thread 1 first, which takes
// every task there is, then as the caller's; and one that says sixty-four and runs it as the caller's alone
static uint32_t put_off_rounds;

static void put_off_second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    put_off_rounds++;
    work(context, 1);
    work(context, 0);
}

static void put_off_first_only(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    put_off_rounds++;
    work(context, 0);
}

typedef struct put_off_game {
    const char *word;                                       // What its ticks' lines start with
    bool (*same)(const purr_world *a, const purr_world *b); // More of two worlds than their hashes and packed bytes, or NULL
    uint64_t (*left)(const purr_world *w);                  // What the statements put off left, field by field, as one number
    void (*did)(const purr_world *w);                       // Checks the game did what the test is of, at its end
    // What each system whose log's run can be shared out is told on a tick, a letter each in the schedule's order
    // (each waits for the one before), or NULL where the test doesn't say: `always` where an entry counts for
    // more than anything asks of it (PUT_OFF_ALWAYS), `ships` as the game ships. 'S' shared out, 'K' kept in
    // order on one thread, '?' either.
    const char *always, *ships;
} put_off_game;

// After a tick on a pool that's one thread: what the systems that asked were told
static void put_off_told(const put_off_game *game)
{
    const uint32_t asked = atomic_exchange(&put_off_asked, 0u);
#ifdef PURR_PUT_OFF_IN_ORDER
    (void)game;
    PURR_CHECK(asked == 0u); // Nothing is logged, and nothing asks
#else
    const char *told = put_off_weight == 1u ? game->ships : game->always;
    if (!told) return;
    PURR_CHECK(asked == strlen(told)); // Each of them was worth threads this tick, and asked once
    for (uint32_t i = 0; i < asked && i < PUT_OFF_ASKS && told[i]; i++) {
        if (told[i] != '?' && put_off_said[i] != (told[i] == 'S')) {
            printf("    the system that asks at %u was told '%c', not '%c'\n", i, put_off_said[i] ? 'S' : 'K', told[i]);
            PURR_CHECK(put_off_said[i] == (told[i] == 'S'));
        }
    }
#endif
}

// The world as the bytes a snapshot is sent as
static bool put_off_same_packed(const purr_world *a, const purr_world *b)
{
    const uint32_t size = purr_world_pack(a, NULL, 0);
    if (size == 0 || size != purr_world_pack(b, NULL, 0)) return false;
    uint8_t *x = malloc(size), *y = malloc(size);
    bool same = x && y;
    if (same) {
        purr_world_pack(a, x, size);
        purr_world_pack(b, y, size);
        same = memcmp(x, y, size) == 0;
    }
    free(x);
    free(y);
    return same;
}

static bool put_off_same(const put_off_game *game, const purr_world *a, const purr_world *b)
{
    return purr_world_hash(a) == purr_world_hash(b) && put_off_same_packed(a, b) && (!game->same || game->same(a, b));
}

static uint64_t put_off_mixed(const uint64_t h, const void *bytes, const size_t size)
{
    uint64_t out = h;
    for (size_t i = 0; i < size; i++) out = (out ^ ((const uint8_t *)bytes)[i]) * 0x100000001b3ull;
    return out;
}
#define PUT_OFF_MIX(h, value) put_off_mixed((h), &(value), sizeof(value))
#define PUT_OFF_SEED 0xcbf29ce484222325ull

static void put_off_compare(const put_off_game *game, const purr_jobs *jobs, const bool beside, const bool print)
{
    static purr_world one, many, one_was, many_was, kept, again;
    uint64_t hashes[PUT_OFF_TICKS] = {0};
    // (On a pool of several threads the systems ask as they finish: the order isn't looked at there)
    const bool told = jobs->run == put_off_second_first || jobs->run == put_off_first_only;
    purr_world_init(&one, 1.0f);
    purr_world_init(&many, 1.0f);
    for (int i = 0; i < PUT_OFF_TICKS; i++) {
        if (beside) {
            purr_world_copy(&one_was, &one);
            purr_world_copy(&many_was, &many);
        }
        if (i == PUT_OFF_KEPT_AT) purr_world_copy(&kept, &many);
        purr_world_tick(&one);
        atomic_store(&put_off_asked, 0u);
        purr_world_tick_on(&many, jobs);
        if (told) put_off_told(game);
        PURR_CHECK(put_off_same(game, &one, &many));
        hashes[i] = purr_world_hash(&many);
        if (print) {
            printf("%s %d %016llx %016llx\n", game->word, i, (unsigned long long)purr_world_hash(&one), (unsigned long long)game->left(&one));
        }
        if (beside) {
            purr_world_free(&one_was);
            purr_world_free(&many_was);
        }
    }
    // A rollback: the kept tick and those after it, run again on threads, are the same worlds
    purr_world_copy(&again, &kept);
    for (int i = PUT_OFF_KEPT_AT; i < PUT_OFF_TICKS; i++) {
        atomic_store(&put_off_asked, 0u);
        purr_world_tick_on(&again, jobs);
        if (told) put_off_told(game);
        PURR_CHECK(purr_world_hash(&again) == hashes[i]);
    }
    PURR_CHECK(put_off_same(game, &one, &again));
    // Every entry was pushed to the log of the task that ran its row (put_off_strayed)
    PURR_CHECK(atomic_load(&put_off_strayed) == 0u);
    game->did(&one);
    purr_world_free(&again);
    purr_world_free(&kept);
    purr_world_free(&many);
    purr_world_free(&one);
}

// How often a log's run was shared out [0] and kept in order on one thread [1] on the one-thread pools, as the
// game ships and with every log that can be shared out shared
static uint32_t put_off_ships[2], put_off_always[2];

// The game on each of the one-thread pools, as it ships and then with every log that can be shared out shared.
// On these a log's shares are run one after another, the one with most entries first, which is no order the
// entries were pushed in: an entity's changes come out one thread's only if each share has all of its entity's
// entries, in the rows' order. Gives the entries the ticks on a pool logged (a run's PUT_OFF_TICKS_ON_THREADS of
// them), which is the same on each and none where the rows are in order.
static uint32_t put_off_fakes(const put_off_game *game)
{
    const purr_jobs fake8 = {.threads = 8u, .run = put_off_second_first};
    const purr_jobs fake2 = {.threads = 2u, .run = put_off_second_first};
    const purr_jobs fake64 = {.threads = 64u, .run = put_off_first_only};
    put_off_rounds = 0;
    atomic_store(&put_off_logged, 0u);
    atomic_store(&put_off_shared, 0u);
    atomic_store(&put_off_kept, 0u);
    put_off_weight = 1u;
    put_off_compare(game, &fake8, false, true);
    const uint32_t logged = atomic_load(&put_off_logged);
#ifdef PURR_PUT_OFF_IN_ORDER
    PURR_CHECK(logged == 0);
#else
    PURR_CHECK(logged != 0);
    PURR_CHECK(put_off_rounds >= (uint32_t)PUT_OFF_TICKS); // Every tick was worth threads
#endif
    put_off_compare(game, &fake8, true, false);
    PURR_CHECK(atomic_load(&put_off_logged) == 2u * logged);
    put_off_compare(game, &fake2, false, false);
    PURR_CHECK(atomic_load(&put_off_logged) == 3u * logged);
    put_off_compare(game, &fake64, false, false);
    PURR_CHECK(atomic_load(&put_off_logged) == 4u * logged);
    put_off_ships[0] = atomic_exchange(&put_off_shared, 0u);
    put_off_ships[1] = atomic_exchange(&put_off_kept, 0u);
    put_off_weight = PUT_OFF_ALWAYS;
    put_off_compare(game, &fake8, false, false);
    put_off_compare(game, &fake2, true, false);
    put_off_compare(game, &fake64, false, false);
    put_off_weight = 1u;
    put_off_always[0] = atomic_exchange(&put_off_shared, 0u);
    put_off_always[1] = atomic_exchange(&put_off_kept, 0u);
    PURR_CHECK(atomic_load(&put_off_logged) == 7u * logged);
#ifdef PURR_PUT_OFF_IN_ORDER
    PURR_CHECK(put_off_ships[0] + put_off_ships[1] + put_off_always[0] + put_off_always[1] == 0u);
#endif
    PURR_CHECK(purr_scratch_mark() == 0);
    return logged;
}

#ifdef PURR_PUT_OFF_THREADS
// ...and on the platform's pool, where the rows' runs really are at once
static void put_off_pool(const put_off_game *game)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    for (int attempt = 0; attempt < 4; attempt++) {
        put_off_compare(game, pool, false, false);
        put_off_compare(game, pool, true, false);
    }
    // ...and with every log that can be shared out shared, however little the threads have of it
    put_off_weight = PUT_OFF_ALWAYS;
    for (int attempt = 0; attempt < 2; attempt++) {
        put_off_compare(game, pool, false, false);
        put_off_compare(game, pool, true, false);
    }
    put_off_weight = 1u;
}
#endif
