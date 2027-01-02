// Objects in a grid's cells (objects_grid.purr): each goes with the last cell or place that has it, whoever wrote those,
// and a world that's copied, packed or played again has the same ones

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

enum { TICKS = 13 };

PURR_TEST(objects_in_a_grids_cells)
{
    static const struct { const char *said; uint32_t rows, stats; } want[TICKS] = {
        {"33 33/2 33/4 -1/0; 756", 4, 1},
        {"54 54/2 54/4 -1/0; 1 20; 2852", 6, 1},
        {"75 75/2 75/4 -1/0; 2915", 6, 1},
        {"96 96/2 96/4 -1/0; 6492", 6, 1}, // One cell to zero, and another's row goes on in the rest
        {"96 96/2 96/4 -1/0; 6513", 6, 1},
        {"-1 96/2 96/4 -1/0; 6238", 4, 1}, // An entity goes, with the two its cells had
        {"-1 -1/0 96/4 -1/0; 96", 3, 0},   // Every cell to zero
        {"117 -1/0 117/4 -1/0; 2934", 4, 0},
        {"138 -1/0 138/4 -1/0; 189/7 500/8; 3389", 5, 0},
        {"210 -1/0 210/4 -1/0; 3410", 5, 0},
        {"231 -1/0 231/4 -1/0; 3431", 5, 0},
        {"252 -1/0 -1/0 -1/0; 3452", 5, 0},
        {"273 -1/0 -1/0 -1/0; 3473", 5, 0},
    };
    static purr_world w, was, joined;
    static uint8_t bytes[1 << 20];
    uint64_t hashes[TICKS];
    purr_world_init(&w, 1.0f);
    for (int t = 0; t < TICKS; t++) {
        purr_world_tick(&w);
        hashes[t] = purr_world_hash(&w);
        const purr_str said = purr_text_view(w.Board.said);
        const uint32_t rows = w.purr_stores[0].live_count, stats = w.purr_stores[2].live_count; // (And its rows' lists)
        PURR_CHECK(w.purr_stores[1].live_count == rows);
        if (want[t].rows == rows && want[t].stats == stats && purr_str_eq(said, purr_str_from_cstr(want[t].said))) continue;
        printf("    tick %d: %.*s, %u rows, %u stats\n", t + 1, (int)said.bytes, said.ptr, rows, stats);
        PURR_CHECK(false);
    }
    // ToBytes and FromBytes: one mark in two cells and a field comes back as one for each cell
    PURR_CHECK(purr_str_eq(purr_text_view(w.Flags.said), purr_str_from_cstr("324 70: 69 0 4 3, 1 1 1004 1, 2 1 -1 2,")));
    PURR_CHECK(w.purr_stores[3].live_count == 3);
    purr_world_free(&w);
    // One that joins as bytes, and so counts who has each object anew, is the same match from then on
    purr_world_init(&w, 1.0f);
    for (int t = 0; t < TICKS; t++) {
        const uint32_t size = purr_world_pack(&w, bytes, sizeof bytes);
        PURR_CHECK(size && size <= sizeof bytes && purr_world_unpack(&joined, bytes, size));
        for (int k = t; k < TICKS; k++) {
            purr_world_tick(&joined);
            PURR_CHECK(purr_world_hash(&joined) == hashes[k]);
        }
        purr_world_free(&joined);
        purr_world_copy(&was, &w);
        const uint64_t before = purr_world_hash(&was);
        purr_world_tick(&w);
        PURR_CHECK(purr_world_hash(&was) == before);
        purr_world_tick(&was);
        PURR_CHECK(purr_world_hash(&was) == hashes[t]);
        purr_world_free(&was);
    }
    purr_world_free(&w);
}
