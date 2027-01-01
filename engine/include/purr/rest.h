#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/entity.h"
#include "purr/table.h"

// Chunks at rest: a system's chunk that it left as it was, left alone until something it goes by is written.
//
// purrc writes the calls, for a system that says [Rests] (compiler/src/rest_codegen.inc). A run of a chunk's rows is
// known to change nothing by one of two numbers, each made of which writing of a page (purr/page.h, Versions) the
// chunk's pages are:
//
// - of the pages its first tests read, where they turned every row away;
// - of every page of the chunk it reads or changes, where it ran and left them all as they were, for a system whose
//   rows go by nothing else, or by nothing else but what is above them (purr_rest_above). The same code on the same
//   bytes does the same again.
//
// A number is true of every world that has those pages: a snapshot, a world set back to one, another thread's. None
// of it is part of a match's state, and one that's let go of costs its chunk a run and changes nothing.

enum {
    PURR_REST_FEWEST = 16, // A chunk of fewer rows is run: that costs no more than asking
    PURR_REST_SLOTS = 16, // What is above a chunk's rows, at most (purr_rest_above)
};

// `key`: which writing of each page it was given, or 0 where one was written since the world was last hashed, of which
// nothing can be said. `holds`: what they hold, whichever writing that is.
typedef struct purr_rest {
    uint64_t key, holds;
} purr_rest;

// The numbers of `rows` rows of a chunk, for `what` (a system and which of its two numbers), and then with the pages of
// `lanes` columns from `first` on
purr_rest purr_rest_start(uint32_t what, uint32_t archetype, uint32_t chunk, uint32_t rows);
void purr_rest_lanes(purr_rest *r, const purr_table *t, const purr_columns *c, uint32_t chunk, uint32_t first, uint32_t lanes);
// Which of the rows a predicted tick leaves as they are (purr_far), by the marks themselves: they're written anew for each
// prediction, and no hash is made of a predicted world, so their page wouldn't say that they're the same again. Nothing
// where the chunk's archetype has none (UINT16_MAX)
void purr_rest_marks(purr_rest *r, const purr_table *t, const purr_columns *c, uint32_t chunk, uint32_t column, uint32_t rows);
// From here on it's the other of a system's two numbers
void purr_rest_more(purr_rest *r);

// Whether a run of what has this number changed nothing, and that it did. Never of 0
bool purr_rest_kept(uint64_t key);
void purr_rest_keep(uint64_t key);

// Whether pages holding this were asked about before, which is when a chunk is worth a run that can find it at rest:
// one written in place has pages of another writing after it, whatever it wrote
bool purr_rest_seen(uint64_t holds);

// purr_table_lanes_begin for such a run: each lane is a copy, read and written there, so that where no row changed
// the page it's of stays, at the writing it was (purr_table_lanes_end)
void purr_rest_lanes_begin(purr_table *t, const purr_columns *c, uint32_t chunk, uint32_t first, uint32_t lanes, const uint8_t **in,
                           uint8_t **out);

// What the rows of a chunk go by above them: the links up, and what the entities up there hold.
//
// Few entities are above most chunks (a level's root, a room), and those are each asked what they hold. Where every row
// has a parent of its own, those lie in few chunks, as they were spawned together, and a chunk of them is asked which
// writing it is, as the rows' own is.
typedef struct purr_rest_above {
    uint64_t parents;  // Every link up from the rows, in their order
    uint16_t entities; // The slots that are an entity, first
    uint16_t chunks;   // ...and those that are a chunk: its archetype and which of its chunks
    uint32_t many;     // There is more above them than fits here, and nothing is said
    union {
        purr_entity entity;
        struct {
            uint32_t archetype, chunk;
            uint64_t none;
        } of;
    } slots[PURR_REST_SLOTS];
} purr_rest_above;

// The entities above some rows, as they're found: each once. Room for a parent and one above it for each row of a chunk
enum { PURR_REST_FOUND = 2048 };
typedef struct purr_rest_found {
    uint32_t count;
    uint16_t at[2 * PURR_REST_FOUND]; // By the entity's number, 1 + where it is below
    purr_entity entity[PURR_REST_FOUND];
    uint32_t archetype[PURR_REST_FOUND], chunk[PURR_REST_FOUND];
} purr_rest_found;

void purr_rest_found_start(purr_rest_found *f);
// 1: it's new there. 0: it was there, and so is what is above it. -1: there are too many
int purr_rest_found_add(purr_rest_found *f, purr_entity e, uint32_t archetype, uint32_t chunk);
// Their slots: false where they need more than there are
bool purr_rest_found_slots(const purr_rest_found *f, purr_rest_above *to);

// One more of what is held above, into the number of it
uint64_t purr_rest_mix(uint64_t from, const void *of, size_t bytes);

// What was found above a chunk's rows, by a number of its entities and of the world's links
bool purr_rest_above_of(uint64_t key, purr_rest_above *to);
void purr_rest_above_keep(uint64_t key, const purr_rest_above *above);

// A chunk's number with the number of what is above its rows: 0 where nothing can be said of that, and the chunk's own
// where that is PURR_REST_NO_ABOVE
#define PURR_REST_NO_ABOVE UINT64_C(1)
uint64_t purr_rest_under(uint64_t key, uint64_t above);

// Rows at rest, in a chunk where others aren't: a crate among the walls it's stored with, as one scene's objects are.
//
// Such a chunk is another writing after every tick. So for one that keeps being run, what its rows held as they were
// last run or left alone is kept, and which of them that run left as they were. A row that holds the same again, with
// the same above it, is left alone again. Few chunks need it, and only those have it: a chunk that comes to rest is
// left alone by its number, and one whose rows all move is tried again only now and then.
typedef struct purr_rest_rows purr_rest_rows;

// Lanes a system reads, or changes: none, where the first is UINT16_MAX
typedef struct purr_rest_span {
    uint32_t first, lanes;
    bool written;
} purr_rest_span;

enum {
    PURR_REST_ROWS_FEWEST = 64, // Fewer are all run
    PURR_REST_ROWS_MOST = 1024, // A chunk has no more
    PURR_REST_RUNS = 4,         // A chunk is run so many times before its rows are kept: most come to rest before that
};

// A build with PURR_REST_CHECKS runs every row, and says of one that would have been left alone that it changed
#ifdef PURR_REST_CHECKS
#define PURR_REST_RUNS_ALL true
#else
#define PURR_REST_RUNS_ALL false
#endif

// What is kept of a chunk's rows, taken from where other threads would find it. NULL: nothing is, and all are run
purr_rest_rows *purr_rest_rows_take(uint32_t system, uint32_t archetype, const purr_table *t, const purr_columns *c, uint32_t chunk,
                                    const purr_rest_span *spans, uint32_t count);
// Which of them to run, given the number of what is above them. NULL: all, and it was given back
purr_rest_rows *purr_rest_rows_ask(purr_rest_rows *r, const purr_table *t, const purr_columns *c, uint32_t chunk, const purr_rest_span *spans,
                                   uint32_t count, uint64_t above, bool runs_all);
// Whether none is to be run: then it was given back
bool purr_rest_rows_none(purr_rest_rows *r);
// The next rows to run from `at` on, as purr_table_run gives a chunk's entities
uint32_t purr_rest_rows_run(const purr_rest_rows *r, uint32_t *at, uint32_t to);
// They were run, and the lanes they change are the table's again: which came to nothing is kept, and it's given back.
// False: a row that was to be left alone changed
bool purr_rest_rows_ran(purr_rest_rows *r, const purr_table *t, const purr_columns *c, uint32_t chunk, const purr_rest_span *spans,
                        uint32_t count);

// For tests: lets go of all that's kept, and turns keeping off or on. A program starts with it on
void purr_rest_forget(void);
void purr_rest_set(bool on);

// In a build with PURR_REST_CHECKS a chunk that would be left alone is run, and one that changes something ends the
// program here
_Noreturn void purr_rest_broken(const char *system, uint32_t archetype, uint32_t chunk);
