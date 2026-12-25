// The intake check's first tests, part of the away_release test's
// program.
//
// A world of away_release.purr's notes, as bytes, in which a note's text is a handle that no world the game made
// could hold, and which purr_world_unpack refuses:
// - A place past its heap's places. Taken in, a read of the text read past the heap's page table: ASan's
//   heap-buffer-overflow in purr_text_read. So this test never reads it.
// - The block another note's text names, in the same run's heap. Taken in and ticked once, the first of the two
//   rows let go of the block, the second took it for its own new text and then let go of its old handle, the same
//   block, and a later row of that run took it. Two notes then named one block, and one read the other's text. The
//   world's heap held together all the while: nothing but a check that each block is named once finds it. When it
//   was shown, notes 0 and 19 (run 19) were given one block, and notes 19 and 53 named one after.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/intake.h"
#include "purr_test.h"

#define NOTES 256u

// The world as bytes: its length, in memory the caller frees.
static uint8_t *packed_world(const purr_world *w, uint32_t *size)
{
    *size = purr_world_pack(w, NULL, 0);
    uint8_t *bytes = malloc(*size);
    if (bytes && purr_world_pack(w, bytes, *size) != *size) *size = 0;
    return bytes;
}

// The run whose heap a text's block is in.
static uint32_t run_of_text(const purr_text t)
{
    return (uint32_t)(t.at >> PURR_HANDLE_RUN_SHIFT) & (PURR_HEAP_RUNS - 1u);
}

// The notes' entities, in their rows' order: how many.
static uint32_t notes_in(const purr_world *w, purr_entity *out)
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

// A world ticked twice, its notes' entities in `notes`: how many.
static uint32_t ticked_world(purr_world *w, purr_entity *notes)
{
    purr_world_init(w, 1.0f);
    purr_world_tick(w);
    purr_world_tick(w);
    return notes_in(w, notes);
}

// Whether a note's text reads as Write made it on a tick: "note <id> on tick <tick> ", and the tail for some.
static bool reads_its_own(purr_world *w, const purr_entity e, const uint32_t tick)
{
    const Note note = purr_get_Note(w, e);
    char expected[160];
    snprintf(expected, sizeof expected, "note %d on tick %u %s", note.id, tick,
             note.id % 7 == 3 ? "and a longer tail that takes a block of a bigger size" : "");
    const purr_str s = purr_text_read(&w->heap, note.text);
    return s.bytes == (int32_t)strlen(expected) && memcmp(s.ptr, expected, (size_t)s.bytes) == 0;
}

PURR_TEST(away_release_intake_refuses_a_text_past_its_heaps_places)
{
    static purr_world w;
    static purr_entity notes[NOTES];
    PURR_REQUIRE(ticked_world(&w, notes) == NOTES);
    Note note = purr_get_Note(&w, notes[0]);
    const uint32_t where = PURR_WHERE_Note | run_of_text(note.text) << PURR_WHERE_RUN_SHIFT;
    const purr_heap *h = purr_heaps_of(&w.heap, where >> PURR_WHERE_HEAP_SHIFT);
    note.text.at = purr_handle_of(where, (uint64_t)(h->pages + 1u) << PURR_HEAP_PAGE_SHIFT);
    PURR_CHECK(purr_set_Note(&w, notes[0], note));
    uint32_t size;
    uint8_t *bytes = packed_world(&w, &size);
    purr_world_free(&w);
    PURR_REQUIRE(bytes && size);
    (void)purr_intake_last_refusal(NULL); // What any test before refused
    const bool taken = purr_world_unpack(&w, bytes, size);
    free(bytes);
    PURR_CHECK(!taken); // Taken in, a read of the text would go past the page table: never done here
    const char *why = purr_intake_last_refusal(NULL);
    PURR_CHECK(why && strstr(why, "names no block"));
    if (taken) purr_world_free(&w);
}

PURR_TEST(away_release_intake_refuses_one_block_named_twice)
{
    static purr_world w;
    static purr_entity notes[NOTES];
    PURR_REQUIRE(ticked_world(&w, notes) == NOTES);
    for (uint32_t i = 0; i < NOTES; i++) PURR_REQUIRE(reads_its_own(&w, notes[i], 1u)); // As the second tick wrote them
    // The first note, and the next whose text is in the same run's heap, given the first's handle
    uint32_t y = 0;
    const uint32_t run = run_of_text(purr_get_Note(&w, notes[0]).text);
    for (uint32_t i = 1; i < NOTES && !y; i++) {
        if (run_of_text(purr_get_Note(&w, notes[i]).text) == run) y = i;
    }
    PURR_REQUIRE(y != 0);
    const int32_t first = purr_get_Note(&w, notes[0]).id;
    Note second = purr_get_Note(&w, notes[y]);
    second.text = purr_get_Note(&w, notes[0]).text;
    PURR_CHECK(purr_set_Note(&w, notes[y], second));
    uint32_t size;
    uint8_t *bytes = packed_world(&w, &size);
    purr_world_free(&w);
    PURR_REQUIRE(bytes && size);
    const bool taken = purr_world_unpack(&w, bytes, size);
    free(bytes);
    PURR_CHECK(!taken);
    const char *why = purr_intake_last_refusal(NULL);
    PURR_CHECK(why && strstr(why, "named already"));
    if (!taken) return;
    // Were it taken in: what that does, a tick later
    printf("    notes %d and %d were given one block, in run %u's heap\n", first, second.id, run);
    purr_world_tick(&w);
    uint32_t wrong = 0, shared = 0;
    for (uint32_t i = 0; i < NOTES; i++) {
        if (reads_its_own(&w, notes[i], 2u)) continue;
        const Note note = purr_get_Note(&w, notes[i]);
        const purr_str s = purr_text_read(&w.heap, note.text);
        if (wrong++ < 4) printf("    note %d reads \"%.*s\"\n", note.id, (int)s.bytes, s.ptr);
    }
    for (uint32_t i = 0; i < NOTES; i++) {
        const Note a = purr_get_Note(&w, notes[i]);
        for (uint32_t j = i + 1; j < NOTES; j++) {
            const Note b = purr_get_Note(&w, notes[j]);
            if (a.text.at == b.text.at && shared++ < 4) printf("    notes %d and %d name one block\n", a.id, b.id);
        }
    }
    PURR_CHECK(wrong == 0);
    PURR_CHECK(shared == 0);
    purr_world_free(&w);
}
