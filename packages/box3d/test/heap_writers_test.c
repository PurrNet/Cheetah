// What a system's C changes of the match's heap is the system's to say:
// builds that check (PURR_HEAP_CHECKS, the sanitize preset) end the program where code a system runs, its C
// among it, hands out, takes back or copies a block of a heap the schedule doesn't know the system changes, as
// another system may be changing that heap on another thread.
//
// FilterColliders clears the flag of each record whose entity's filter was taken away. Its C did that through the
// pointer to Physics that BeginShapes kept, from a system written in Purr that handed it Physics.state alone. Where a
// copy of the world is held across that tick, as a match holds its snapshots, the record's page is the copy's too,
// so writing it copies it: a change of the match's heap, which the schedule let RegisterShapes make beside it. The
// flags are cleared in a system written in C that takes Physics `mut` now (Unfilter), which the schedule keeps every
// other system that changes that heap away from. This holds the tick with a copy held to the same hashes as without.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "filters.h"
#include "purr_test.h"

// bridge.c
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
void b3t_keep(bool on);
int32_t b3t_body_filters(int64_t id, int64_t *out, int32_t room);

enum { TAKEN = 80, LAST = 86 }; // filters.purr takes Unfiltered's filter away at the end of tick 80

static void start(purr_world *w)
{
    b3t_check(true, true);
    b3t_forget();
    b3t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
}

// Whether `e`'s body has a shape of `category`, as C's world has it after the last tick
static bool has_category(purr_world *w, const purr_entity e, const int64_t category)
{
    int64_t got[3 * 8];
    const int32_t count = b3t_body_filters(purr_get_Box3D_Body(w, e).id, got, 8);
    for (int32_t i = 0; i < count && i < 8; i++) {
        if (got[3 * i] == category) return true;
    }
    return false;
}

// Ticks to LAST, each hashed, as a match's is; with `hold`, a copy of the world is held from the tick the filter is
// taken away on, so every page of the next tick starts shared
static void play(uint64_t *hashes, const bool hold, bool *gone)
{
    purr_world w = {0}, held = {0};
    start(&w);
    while (w.Filters.tick < LAST) {
        if (hold && w.Filters.tick == TAKEN) purr_world_copy(&held, &w);
        purr_world_tick(&w);
        hashes[w.Filters.tick] = purr_world_hash(&w);
        if (w.Filters.tick == TAKEN + 1) *gone = !has_category(&w, w.Filters.unfiltered, 64);
    }
    if (hold) purr_world_free(&held);
    purr_world_free(&w);
}

PURR_TEST(box3d_heap_writers_a_filter_taken_away_with_a_copy_held)
{
    static uint64_t plain[LAST + 1], holding[LAST + 1];
    bool gone_plain = false, gone_holding = false;
    play(plain, false, &gone_plain);
    play(holding, true, &gone_holding);
    PURR_CHECK(gone_plain && gone_holding); // The filter is no longer its shape's, either way
    for (int t = TAKEN + 1; t <= LAST; t++) {
        if (holding[t] != plain[t])
            printf("    tick %d: %016llx with a copy held, %016llx without\n", t, (unsigned long long)holding[t],
                   (unsigned long long)plain[t]);
        PURR_CHECK(holding[t] == plain[t]);
    }
}
