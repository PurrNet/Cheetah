#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/entity.h"
#include "purr/table.h"

// What a game's filters (`predict ChasesMe(Enemy enemy, PlayerID player) { ... }`) say of the entities of a confirmed world,
// for the player of the client whose world it is. A yes counts at once, a no only once it has lasted: how long it has is a
// client's alone. Its confirmed worlds have it beside them (purr_game.ask_filters): a copy of one has none, and it's never
// hashed, packed or read by the match's code.

// A row's answer. Those between are a yes, or a no that hasn't lasted yet, with the ticks it has left.
#define PURR_FILTERED_NO 0u     // No, and it lasted
#define PURR_FILTERED_MOST 253u // The most ticks a no waits
#define PURR_FILTERED_NEW 254u  // The world before didn't have the entity
#define PURR_FILTERED_NONE 255u // No filter matches it: it goes by the match's settings, or by what it's under

typedef struct purr_filtered_rows {
    uint8_t *says; // A byte for each row of the table: one of those above
    uint32_t rows;
} purr_filtered_rows;

typedef struct purr_filtered {
    uint32_t holders;
    uint32_t left_out;    // Rows that are PURR_FILTERED_NO
    uint32_t named;       // Rows a filter says yes to that none matched in the world before (and what came under one it says yes to)
    uint32_t turned;      // Entities a filter says yes to now, and didn't in the world before (or that it left out, and that none
    uint32_t turned_room; // matches any more), or that went to another parent: what ran without them has to run again
    purr_entity *turned_to;
    uint32_t arrived;     // Rows yet to be asked about, PURR_FILTERED_NEW: only where another shard's messages came after the rest
    uint32_t count;       // The tables some filter matches rows of
    purr_filtered_rows of[];
} purr_filtered;

purr_filtered *purr_filtered_make(uint32_t count);
void purr_filtered_free(purr_filtered *f);
// Gives `*to` what `from` has (NULL: nothing), and lets go of what it had
void purr_filtered_share(purr_filtered **to, purr_filtered *from);
// The bytes of `rows` rows of table `at`, yet to be written
uint8_t *purr_filtered_room(purr_filtered *f, uint32_t at, uint32_t rows);

// What the world before said of `n` rows of a chunk, by entity: `now` are theirs, `of` maps an archetype to its place among
// `before`'s tables (UINT16_MAX: no filter matches its rows). Written to `out`, or where the chunk has the very same entities,
// the bytes `before` has.
const uint8_t *purr_filtered_before(const purr_filtered *before, const purr_entities *entities, const purr_table *table,
                                    const purr_columns *columns, uint32_t at, uint32_t chunk, const purr_entity *now, uint32_t n,
                                    const uint16_t *of, uint8_t *out);
// From what the filters say now (1, 0, or PURR_FILTERED_NONE) to what counts, in place. A yes lasts `hold` ticks past the last
// one it was said in, `ticks` of which have gone by since the world before.
void purr_filtered_settle(purr_filtered *f, const purr_entity *now, const uint8_t *was, uint8_t *says, uint32_t n, uint32_t hold,
                          uint32_t ticks);

void purr_filtered_turn(purr_filtered *f, purr_entity e); // One more that turned

static inline uint8_t purr_filtered_of(const purr_filtered *f, const uint32_t at, const uint32_t row)
{
    return at < f->count && row < f->of[at].rows ? f->of[at].says[row] : (uint8_t)PURR_FILTERED_NONE;
}
