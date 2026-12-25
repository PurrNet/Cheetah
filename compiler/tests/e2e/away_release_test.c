// away_release.purr: a world whose notes' texts name blocks of other runs' heaps, taken in as bytes, and ticked.
// Write lets go of each note's text in the run of the note's own row, so such a handle is let go of in another
// run's heap. However the runs fall on threads, the world has to come out as one thread's, and a heap that holds
// together.
//
// Until the intake check, the forged texts here named a block another
// note's text named too, which its own run let go of later in the same tick, or a place past that run's places.
// The intake refuses both now (intake/away_release_intake_test.c), so what bytes can still hold is a handle of
// another run's heap that names a block nothing else names: two notes' texts swapped.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_AWAY_THREADS
#include "purr/platform.h"
#endif

#define NOTES 256u
#define TICKS 8

// The world as bytes: its length, in memory the caller frees.
static uint8_t *packed(const purr_world *w, uint32_t *size)
{
    *size = purr_world_pack(w, NULL, 0);
    uint8_t *bytes = malloc(*size);
    if (bytes && purr_world_pack(w, bytes, *size) != *size) *size = 0;
    return bytes;
}

// Whether a world goes to bytes and back in: every heap of it holds together (places_hold, chains_hold), as a
// world a peer is sent has to.
static bool holds_together(const purr_world *w)
{
    static purr_world back;
    uint32_t size;
    uint8_t *bytes = packed(w, &size);
    const bool held = bytes && size && purr_world_unpack(&back, bytes, size) && purr_world_hash(&back) == purr_world_hash(w);
    free(bytes);
    purr_world_free(&back);
    return held;
}

// The run whose heap a text's block is in.
static uint32_t text_run(const purr_text t)
{
    return (uint32_t)(t.at >> PURR_HANDLE_RUN_SHIFT) & (PURR_HEAP_RUNS - 1u);
}

// The notes' entities, in their rows' order: how many.
static uint32_t notes_of(const purr_world *w, purr_entity *out)
{
    const purr_table *t = &w->arch0_Note;
    uint32_t n = 0;
    for (uint32_t c = 0; c < t->chunks; c++) {
        const purr_entity *ent = purr_table_column(t, &purr_columns_arch0_Note, c, 0);
        const uint32_t rows = purr_table_rows(t, purr_columns_arch0_Note.shift, c);
        for (uint32_t i = 0; i < rows && n < NOTES; i++) {
            if (!purr_row_gone(&ent[i])) out[n++] = ent[i];
        }
    }
    return n;
}

// A world of notes whose rows have written their texts in their runs' heaps, a quarter of them then given handles
// of other runs' heaps, as bytes: the size, in memory the caller frees. Each forged note's text is swapped with
// that of a note whose row comes later in the same tick, in a run of a higher number: each row lets go of a block
// of the other's run's heap, and every block is named once.
static uint8_t *forged_world(uint32_t *size, uint32_t *forged)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    purr_world_tick(&w);
    purr_world_tick(&w);
    static purr_entity notes[NOTES];
    const uint32_t n = notes_of(&w, notes);
    bool taken[NOTES] = {false};
    *forged = 0;
    for (uint32_t x = 0; x < n; x += 4) {
        Note forged_note = purr_get_Note(&w, notes[x]);
        const uint32_t run = text_run(forged_note.text);
        for (uint32_t y = x + 1; y < n; y++) {
            const Note owner = purr_get_Note(&w, notes[y]);
            const uint32_t theirs = text_run(owner.text);
            if (taken[y] || y % 4 == 0 || theirs <= run || !owner.text.at) continue;
            taken[y] = true;
            Note other = owner;
            other.text = forged_note.text;
            forged_note.text = owner.text;
            PURR_CHECK(purr_set_Note(&w, notes[x], forged_note));
            PURR_CHECK(purr_set_Note(&w, notes[y], other));
            ++*forged;
            break;
        }
    }
    uint8_t *bytes = packed(&w, size);
    purr_world_free(&w);
    return bytes;
}

// On one thread: the forged notes' rows let go of the blocks of runs whose rows come later, and those rows of the
// forged notes' runs' blocks; the world that comes out holds together, as each such block is let go of once.
PURR_TEST(away_release_forged_handles_from_bytes_leave_a_heap_that_holds)
{
    uint32_t size, forged;
    uint8_t *bytes = forged_world(&size, &forged);
    PURR_REQUIRE(bytes && size);
    PURR_CHECK(forged >= 32u);
    static purr_world w;
    PURR_REQUIRE(purr_world_unpack(&w, bytes, size)); // The intake takes it: each handle names a block that's out, once
    free(bytes);
    for (int t = 0; t < TICKS; t++) {
        purr_world_tick(&w);
        if (!holds_together(&w)) printf("    the heap doesn't hold together after tick %d\n", t);
        PURR_REQUIRE(holds_together(&w));
    }
    purr_world_free(&w);
}

#ifdef PURR_AWAY_THREADS
// The platform's pool, its rounds counted: a test whose ticks never went to the threads fails
typedef struct counted_jobs {
    const purr_jobs *pool;
    uint32_t runs;
} counted_jobs;

static void counted_run(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    counted_jobs *counted = self;
    counted->runs++;
    counted->pool->run(counted->pool->self, work, context);
}

// On threads: the same world, tick by tick, as one thread's.
PURR_TEST(away_release_forged_handles_on_threads_give_what_one_thread_gives)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2) {
        printf("    one core: nothing to compare\n");
        return;
    }
    counted_jobs counted = {.pool = pool};
    const purr_jobs jobs = {.self = &counted, .threads = pool->threads, .run = counted_run};
    uint32_t size, forged;
    uint8_t *bytes = forged_world(&size, &forged);
    PURR_REQUIRE(bytes && size);
    static purr_world one, many;
    PURR_REQUIRE(purr_world_unpack(&one, bytes, size));
    PURR_REQUIRE(purr_world_unpack(&many, bytes, size));
    free(bytes);
    for (int t = 0; t < TICKS; t++) {
        purr_world_tick(&one);
        purr_world_tick_on(&many, &jobs);
        if (purr_world_hash(&one) != purr_world_hash(&many)) printf("    %u threads differ at tick %d\n", pool->threads, t);
        PURR_REQUIRE(purr_world_hash(&one) == purr_world_hash(&many));
        PURR_REQUIRE(holds_together(&many));
    }
    PURR_CHECK(counted.runs > 0);
    purr_world_free(&one);
    purr_world_free(&many);
}
#endif

// Without forged handles, the notes' rows write in every run, and the first tick's let go of the blocks Setup's
// spawns made in run 0's heap, each of another run's but run 0's own rows'. The hash after them was the runtime's
// before such a block was kept apart until the join, natively and on the web: where blocks go back is unchanged.
PURR_TEST(away_release_writes_in_runs)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    purr_world_tick(&w);
    purr_world_tick(&w);
    static purr_entity notes[NOTES];
    const uint32_t n = notes_of(&w, notes);
    PURR_CHECK(n == NOTES);
    uint32_t runs = 0;
    for (uint32_t i = 0; i < n; i++) runs |= 1u << text_run(purr_get_Note(&w, notes[i]).text);
    PURR_CHECK(runs == UINT32_MAX); // All 32
    PURR_CHECK(holds_together(&w));
    for (int t = 0; t < TICKS; t++) purr_world_tick(&w);
    const uint64_t hash = purr_world_hash(&w);
    if (hash != UINT64_C(0xd4e1db270198348f)) printf("    the world ends as 0x%016llx\n", (unsigned long long)hash);
    PURR_CHECK(hash == UINT64_C(0xd4e1db270198348f));
    purr_world_free(&w);
}
