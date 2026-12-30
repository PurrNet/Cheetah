#include <stdlib.h>
#include <string.h>

#include "purr/jobs.h"
#include "purr/net.h"
#include "purr/page.h"
#include "purr/table.h"
#include "purr_test.h"

// purr_same_bytes says what memcmp says, at every length around the 64 and 8 bytes it reads at a time, wherever the runs start and the differing byte is.
PURR_TEST(page_same_bytes_is_what_memcmp_says)
{
    enum { ROOM = 4096 + 64 };
    uint8_t *a = malloc(ROOM);
    uint8_t *b = malloc(ROOM);
    PURR_REQUIRE(a && b);
    uint32_t dice = 12345u;
    for (int i = 0; i < ROOM; i++) {
        dice = dice * 1664525u + 1013904223u;
        a[i] = (uint8_t)(dice >> 24);
    }
    memcpy(b, a, ROOM);
    static const int sizes[] = {0,  1,  2,  7,  8,  9,  15,  16,  17,  31,  32,  33,   63,   64,   65,  71,
                                72, 73, 127, 128, 129, 191, 192, 193, 200, 255, 256, 1000, 4095, 4096};
    int checked = 0;
    for (size_t s = 0; s < sizeof sizes / sizeof sizes[0]; s++) {
        const int size = sizes[s];
        for (int at = 0; at < 9; at++) {
            for (int other = 0; other < 9; other += 4) {
                const uint8_t *x = a + at;
                uint8_t *y = b + other;
                memmove(y, x, (size_t)size);
                PURR_CHECK(purr_same_bytes(x, y, (size_t)size));
                for (int k = 0; k < size; k++) {
                    const int in_round = k % 64;
                    if (size > 200 && in_round > 9 && in_round < 55 && k < size - 9) continue;
                    y[k] ^= 0x40u;
                    PURR_CHECK(!purr_same_bytes(x, y, (size_t)size));
                    PURR_CHECK(purr_same_bytes(x, y, (size_t)k));
                    y[k] ^= 0x40u;
                    checked++;
                }
                y[size] ^= 0xFFu;
                PURR_CHECK(purr_same_bytes(x, y, (size_t)size) == (memcmp(x, y, (size_t)size) == 0));
                y[size] ^= 0xFFu;
            }
        }
    }
    PURR_CHECK(checked > 20000);
    free(a);
    free(b);
}

#if defined(__wasm__) && defined(__wasm_atomics__)
// Malloc asks sbrk for what it lacks, 64 KiB at a time, and the engine's sbrk grows the memory by 16 MiB at least, so
// 64 MiB taken in 32 KiB blocks grows it a few times, not a thousand (a grow of a browser's big shared memory takes
// milliseconds).
PURR_TEST(page_memory_grows_in_big_steps)
{
    enum { BLOCKS = 2048, BLOCK = 32 * 1024 };
    void **blocks = malloc(BLOCKS * sizeof *blocks);
    PURR_REQUIRE(blocks);
    size_t pages = __builtin_wasm_memory_size(0);
    int grows = 0;
    for (int i = 0; i < BLOCKS; i++) {
        blocks[i] = malloc(BLOCK);
        PURR_REQUIRE(blocks[i]);
        memset(blocks[i], i & 0xFF, BLOCK);
        if (__builtin_wasm_memory_size(0) != pages) {
            pages = __builtin_wasm_memory_size(0);
            grows++;
        }
    }
    PURR_CHECK(grows <= 6);
    for (int i = 0; i < BLOCKS; i++) {
        PURR_CHECK(((const uint8_t *)blocks[i])[BLOCK - 1] == (i & 0xFF)); // Each its own
        free(blocks[i]);
    }
    free(blocks);
}
#endif

// A table with megabytes in it: an entity and four numbers a row, in chunks
// of 2,048 rows, so a chunk is a page of 16 KiB and four of 8.
static const uint32_t wide_sizes[] = {sizeof(purr_entity), 4, 4, 4, 4};
static const purr_columns wide = {5, 11, wide_sizes};

static void widen(purr_table *t, const uint32_t rows)
{
    for (uint32_t i = 0; i < rows; i++) {
        const uint32_t row = purr_table_add(t, &wide);
        *(purr_entity *)purr_table_cell(t, &wide, row, 0) = (purr_entity){row, 1};
        for (uint32_t k = 1; k < 5; k++) *(uint32_t *)purr_table_cell(t, &wide, row, k) = row * 2654435761u + k;
    }
}

// A pool that takes turns: the threads it calls in each run the work to its
// end, one after another, and then the caller's does. It says what it was
// asked for.
typedef struct turns {
    uint32_t rounds;
    uint32_t others;
} turns;

static void take_turns(void *self, const uint32_t others, void (*work)(void *context, uint32_t thread), void *context)
{
    turns *t = self;
    t->rounds++;
    t->others = others;
    for (uint32_t thread = others; thread > 0; thread--) work(context, thread);
    work(context, 0);
}

static uint32_t stale_in(const purr_table *t, uint64_t *bytes)
{
    purr_stale_pages stale = {0};
    purr_table_stale(t, &wide, &stale);
    const uint32_t count = stale.count;
    if (bytes) *bytes = stale.bytes;
    (void)purr_pages_hash(&stale, NULL);
    return count;
}

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// Snapshots let go of on another thread, as a server lets go of a kept tick's world on its pool, while the table they
// share pages with is written, copied and let go of on this one
typedef struct letting_go {
    purr_table *kept;
    uint32_t count;
    uint32_t next; // Kept tables handed over so far
} letting_go;

static DWORD WINAPI let_kept_go(void *context)
{
    letting_go *l = context;
    for (uint32_t done = 0; done < l->count;) {
        if (__atomic_load_n(&l->next, __ATOMIC_ACQUIRE) <= done) continue;
        purr_table_free(&l->kept[done++], &wide);
    }
    return 0;
}

PURR_TEST(page_references_hold_while_another_thread_lets_snapshots_go)
{
    enum { ROUNDS = 400 };
    purr_table a = {0};
    purr_table twin = {0};
    widen(&a, 20000);
    widen(&twin, 20000);
    letting_go l = {calloc(ROUNDS, sizeof(purr_table)), ROUNDS, 0};
    PURR_REQUIRE(l.kept != NULL);
    HANDLE thread = CreateThread(NULL, 0, let_kept_go, &l, 0, NULL);
    PURR_REQUIRE(thread != NULL);
    uint32_t dice = 99u;
    for (uint32_t round = 0; round < ROUNDS; round++) {
        // A tick's world kept, and handed over to be let go of a little later: each of the table's pages is shared
        // with it as this thread writes some of them (a copy where it's shared, in place where it isn't any more)
        purr_table_copy(&l.kept[round], &a, &wide);
        purr_table snapshot = {0};
        purr_table_copy(&snapshot, &a, &wide);
        for (uint32_t k = 0; k < 64; k++) {
            dice = dice * 1664525u + 1013904223u;
            const uint32_t row = (dice >> 8) % 20000u, column = 1u + (dice >> 4) % 4u;
            *(uint32_t *)purr_table_cell(&a, &wide, row, column) = dice;
            *(uint32_t *)purr_table_cell(&twin, &wide, row, column) = dice;
        }
        purr_table_free(&snapshot, &wide);
        if (round >= 3u) __atomic_store_n(&l.next, round - 2u, __ATOMIC_RELEASE);
    }
    __atomic_store_n(&l.next, (uint32_t)ROUNDS, __ATOMIC_RELEASE);
    PURR_CHECK(WaitForSingleObject(thread, INFINITE) == WAIT_OBJECT_0);
    CloseHandle(thread);
    // Every page the table has is its own again, and holds what the twin that shared nothing does
    uint32_t shared = 0;
    for (uint32_t i = 0; i < a.chunks * wide.count; i++) shared += purr_page_refs(a.pages[i]) != 1u;
    PURR_CHECK(shared == 0);
    PURR_CHECK(purr_table_hash(PURR_HASH_START, &a, &wide) == purr_table_hash(PURR_HASH_START, &twin, &wide));
    free(l.kept);
    purr_table_free(&a, &wide);
    purr_table_free(&twin, &wide);
}
#endif

// Pages let go of are handed out again, more than a thread keeps of them going through the shared ones, at every
// size kept spare (the entity table's slots and its index's among them) and at one that isn't: each comes back
// zeroed, its own and whole
PURR_TEST(page_spares_of_every_kept_size_come_back_zeroed_and_apart)
{
    enum { COUNT = 700 };
    static const uint32_t sizes[] = {4, 12, 24, 4096, 6144, 16384, 24576, 32768, 65536, 5000};
    purr_page **pages = calloc(COUNT, sizeof *pages);
    PURR_REQUIRE(pages != NULL);
    for (uint32_t s = 0; s < sizeof sizes / sizeof sizes[0]; s++) {
        const uint32_t size = sizes[s];
        for (uint32_t round = 0; round < 3; round++) {
            for (uint32_t i = 0; i < COUNT; i++) {
                pages[i] = purr_page_new(size);
                PURR_REQUIRE(pages[i]->size == size && purr_page_refs(pages[i]) == 1u);
                const uint8_t *bytes = purr_page_data(pages[i]);
                uint32_t nonzero = 0;
                for (uint32_t b = 0; b < size; b++) nonzero += bytes[b] != 0;
                PURR_CHECK(nonzero == 0);
                PURR_CHECK(pages[i]->was == 0 && pages[i]->hashed == UINT32_MAX);
                memset(purr_page_data(pages[i]), (int)(i & 0xffu) | 1, size);
            }
            // Each is apart from the others: none was written over by another's bytes
            uint32_t wrong = 0;
            for (uint32_t i = 0; i < COUNT; i++) {
                const uint8_t *bytes = purr_page_data(pages[i]);
                wrong += bytes[0] != (uint8_t)((i & 0xffu) | 1) || bytes[size - 1u] != (uint8_t)((i & 0xffu) | 1);
            }
            PURR_CHECK(wrong == 0);
            for (uint32_t i = 0; i < COUNT; i++) purr_page_release(pages[i], 1);
        }
    }
    free(pages);
    purr_pages_free();
}

PURR_TEST(page_stale_pages_are_hashed_on_threads_before_the_hash)
{
    purr_table a = {0};
    purr_table b = {0};
    widen(&a, 60000);
    widen(&b, 60000);
    const uint64_t alone = purr_table_hash(PURR_HASH_START, &b, &wide);

    uint64_t bytes = 0;
    const uint32_t pages = stale_in(&a, &bytes);
    PURR_CHECK(pages == a.chunks * wide.count && bytes == 60000u * 32u);

    turns pool = {0};
    const purr_jobs jobs = {.self = &pool, .threads = 12, .run_some = take_turns};
    purr_stale_pages stale = {0};
    purr_table_stale(&a, &wide, &stale);
    PURR_CHECK(purr_pages_hash(&stale, &jobs) == pages && stale.pages == NULL && stale.count == 0);
    PURR_CHECK(pool.rounds == 1 && pool.others == 3);
    PURR_CHECK(stale_in(&a, NULL) == 0);
    PURR_CHECK(purr_table_hash(PURR_HASH_START, &a, &wide) == alone);

    *(uint32_t *)purr_table_cell(&a, &wide, 31000, 2) = 7;
    *(uint32_t *)purr_table_cell(&b, &wide, 31000, 2) = 7;
    purr_table_stale(&a, &wide, &stale);
    PURR_CHECK(stale.count == 1 && stale.bytes == 2048u * 4u);
    PURR_CHECK(purr_pages_hash(&stale, &jobs) == 0 && pool.rounds == 1);
    PURR_CHECK(stale_in(&a, NULL) == 1);
    PURR_CHECK(purr_table_hash(PURR_HASH_START, &a, &wide) == purr_table_hash(PURR_HASH_START, &b, &wide));
    PURR_CHECK(purr_table_hash(PURR_HASH_START, &a, &wide) != alone);

    const purr_jobs two = {.self = &pool, .threads = 2, .run_some = take_turns};
    const purr_jobs every = {.self = &pool, .threads = 12};
    const purr_jobs one = {.self = &pool, .threads = 1, .run_some = take_turns};
    for (int kind = 0; kind < 3; kind++) {
        for (uint32_t row = 0; row < 60000u; row += 2048u) {
            ((purr_entity *)purr_table_cell(&a, &wide, row, 0))->lineage += 1;
            ((purr_entity *)purr_table_cell(&b, &wide, row, 0))->lineage += 1;
            *(uint32_t *)purr_table_cell(&a, &wide, row, 1) ^= 0x5Au;
            *(uint32_t *)purr_table_cell(&b, &wide, row, 1) ^= 0x5Au;
        }
        purr_table_stale(&a, &wide, &stale);
        PURR_CHECK(stale.count == 2u * a.chunks && stale.bytes == 60000u * 20u);
        const uint32_t rounds = pool.rounds;
        const uint32_t hashed = purr_pages_hash(&stale, kind == 0 ? &two : kind == 1 ? &every : &one);
        PURR_CHECK(hashed == (kind == 0 ? 2u * a.chunks : 0u));
        PURR_CHECK(pool.rounds == rounds + (kind == 0 ? 1u : 0u));
        if (kind == 0) PURR_CHECK(pool.others == 1);
        PURR_CHECK(purr_table_hash(PURR_HASH_START, &a, &wide) == purr_table_hash(PURR_HASH_START, &b, &wide));
    }
    purr_table_free(&a, &wide);
    purr_table_free(&b, &wide);
}

// Waiting for memory (purr_memory_wait): a little longer each time, and no
// more once it has waited ten seconds in all; on the web, not at all.
PURR_TEST(page_memory_wait_stops_after_ten_seconds)
{
    uint32_t waited = 0;
#ifdef __wasm__
    PURR_CHECK(!purr_memory_wait(16u, &waited) && waited == 0);
#else
    PURR_CHECK(purr_memory_wait(16u, &waited) && waited == 1u);
    PURR_CHECK(purr_memory_wait(16u, &waited) && waited == 2u);
    PURR_CHECK(purr_memory_wait(16u, &waited) && waited == 4u);
    waited = 9998u;
    PURR_CHECK(purr_memory_wait(16u, &waited) && waited == 10000u); // The last step is what's left
    PURR_CHECK(!purr_memory_wait(16u, &waited) && waited == 10000u);
#endif
    char figures[512];
    PURR_CHECK(purr_memory_figures(figures, sizeof figures) > 0 && strncmp(figures, "this program has ", 17) == 0);
    PURR_CHECK(purr_memory_figures(figures, 8u) == 7u && figures[7] == '\0'); // Cut short to fit
}

PURR_TEST(page_try_retain_succeeds_below_limit_and_refuses_at_saturation)
{
    purr_page *p = purr_page_new(64u);
    PURR_REQUIRE(p != NULL && purr_page_refs(p) == 1u);
    PURR_CHECK(purr_page_try_retain(p));
    PURR_CHECK(purr_page_refs(p) == 2u);
    purr_page_release(p, 1u);
    PURR_CHECK(purr_page_refs(p) == 1u);

    // One below the saturation cap succeeds, then saturation refuses without wrapping.
    __atomic_store_n(&p->refs, UINT32_MAX - 2u, __ATOMIC_RELAXED);
    PURR_CHECK(purr_page_try_retain(p));
    PURR_CHECK(purr_page_refs(p) == UINT32_MAX - 1u);
    PURR_CHECK(!purr_page_try_retain(p));
    PURR_CHECK(purr_page_refs(p) == UINT32_MAX - 1u);

    __atomic_store_n(&p->refs, 1u, __ATOMIC_RELAXED);
    purr_page_release(p, 1u);
    purr_pages_free();
}

// Batch release handles NULLs, shared pages, sole-owner pages, non-spare sizes, and spare-pool overflow identically to single releases.
PURR_TEST(page_release_many_handles_shared_sole_null_and_overflow)
{
    enum { N = 400 };
    purr_page *pages[N];
    purr_page *kept = purr_page_new(4096u);
    purr_page *odd = purr_page_new(5000u); // Non-spare size
    PURR_REQUIRE(kept && odd);
    memset(purr_page_data(kept), 0x5A, 4096u);
    purr_page_retain(kept); // refs == 2 (sole-owner fast path 1 -> 2)
    PURR_CHECK(purr_page_refs(kept) == 2u);
    purr_page_retain(kept); // refs == 3 (shared path 2 -> 3)
    PURR_CHECK(purr_page_refs(kept) == 3u);

    for (uint32_t i = 0; i < N; i++) {
        if (i == 0) pages[i] = NULL;
        else if (i == 1) pages[i] = kept;
        else if (i == 2) pages[i] = odd;
        else pages[i] = purr_page_new(4096u);
    }
    purr_page_release_many(pages, N);
    PURR_CHECK(purr_page_refs(kept) == 2u);
    PURR_CHECK(((const uint8_t *)purr_page_data(kept))[0] == 0x5Au && ((const uint8_t *)purr_page_data(kept))[4095] == 0x5Au);

    // Full copy (keep == size) leaves every byte intact and releases cleanly via sole-owner path.
    purr_page *copy = purr_page_own_copy(kept, 1u, 4096u);
    PURR_CHECK(purr_page_refs(copy) == 1u && purr_page_refs(kept) == 1u);
    PURR_CHECK(memcmp(purr_page_data(copy), purr_page_data(kept), 4096u) == 0);
    purr_page_release(copy, 1u);
    purr_page_release(kept, 1u);
    purr_pages_free();
}
