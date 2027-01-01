#include "purr/filtered.h"

#include <stdlib.h>
#include <string.h>

#include "purr/page.h"

// See purr/filtered.h.

purr_filtered *purr_filtered_make(const uint32_t count)
{
    purr_filtered *f = purr_alloc_zeroed(1u, sizeof *f + count * sizeof f->of[0]);
    f->holders = 1u;
    f->count = count;
    return f;
}

void purr_filtered_free(purr_filtered *const f)
{
    if (!f || __atomic_sub_fetch(&f->holders, 1u, __ATOMIC_ACQ_REL) != 0u) return;
    for (uint32_t i = 0u; i < f->count; i++) free(f->of[i].says);
    free(f->turned_to);
    free(f);
}

void purr_filtered_share(purr_filtered **const to, purr_filtered *const from)
{
    if (*to == from) return;
    if (from) __atomic_fetch_add(&from->holders, 1u, __ATOMIC_RELAXED);
    purr_filtered_free(*to);
    *to = from;
}

uint8_t *purr_filtered_room(purr_filtered *const f, const uint32_t at, const uint32_t rows)
{
    f->of[at].rows = rows;
    f->of[at].says = rows ? purr_alloc(rows) : NULL;
    return f->of[at].says;
}

const uint8_t *purr_filtered_before(const purr_filtered *const before, const purr_entities *const entities, const purr_table *const table,
                                    const purr_columns *const columns, const uint32_t at, const uint32_t chunk, const purr_entity *const now,
                                    const uint32_t n, const uint16_t *const of, uint8_t *const out)
{
    if (!before) {
        memset(out, (int)PURR_FILTERED_NEW, n);
        return out;
    }
    const uint32_t from = chunk << columns->shift;
    const uint32_t had = chunk < table->chunks ? purr_table_rows(table, columns->shift, chunk) : 0u;
    const purr_entity *const then = had ? purr_table_column(table, columns, chunk, 0u) : NULL;
    const uint32_t known = from < before->of[at].rows ? before->of[at].rows - from : 0u;
    const uint8_t *const said = known ? before->of[at].says + from : NULL;
    const uint32_t same = had < known ? had : known;
    if (same >= n && (now == then || memcmp(now, then, (size_t)n * sizeof *now) == 0)) return said;
    for (uint32_t i = 0u; i < n; i++) {
        if (i < same && purr_entity_equal(now[i], then[i])) {
            out[i] = said[i];
            continue;
        }
        out[i] = (uint8_t)PURR_FILTERED_NEW;
        if (purr_row_gone(&now[i]) || !purr_entity_alive(entities, now[i])) continue;
        const purr_location was = purr_entity_location(entities, now[i]);
        out[i] = was.archetype == PURR_ARCHETYPE_NONE || of[was.archetype] == UINT16_MAX ? (uint8_t)PURR_FILTERED_NONE
            : purr_filtered_of(before, of[was.archetype], was.row);
    }
    return out;
}

static void turned_room(purr_filtered *const f, const uint32_t more)
{
    if (f->turned + more <= f->turned_room) return;
    const uint32_t had = f->turned_room;
    f->turned_room = f->turned + more > 2u * had ? f->turned + more : 2u * had;
    f->turned_to = purr_realloc(f->turned_to, (size_t)had * sizeof *f->turned_to, (size_t)f->turned_room * sizeof *f->turned_to);
}

void purr_filtered_turn(purr_filtered *const f, const purr_entity e)
{
    turned_room(f, 1u);
    f->turned_to[f->turned++] = e;
}

void purr_filtered_settle(purr_filtered *const f, const purr_entity *const now, const uint8_t *const was, uint8_t *const says,
                          const uint32_t n, const uint32_t hold, const uint32_t ticks)
{
    const uint8_t yes = (uint8_t)(hold < 1u ? 1u : hold > PURR_FILTERED_MOST ? PURR_FILTERED_MOST : hold);
    const uint8_t gone = (uint8_t)(ticks > yes ? yes : ticks);
    for (uint32_t from = 0u; from < n; from += 128u) { // No branches, and counts of a byte: clang runs it 16 rows at a time
        const uint32_t to = n - from < 128u ? n : from + 128u;
        uint8_t no = 0u, first = 0u, yet = 0u;
        for (uint32_t i = from; i < to; i++) {
            const uint8_t w = was[i], s = says[i];
            const uint8_t left = w >= PURR_FILTERED_NEW ? 0u : w > gone ? (uint8_t)(w - gone) : 0u;
            const uint8_t is = s == PURR_FILTERED_NONE ? s : s ? yes : left;
            says[i] = is;
            no = (uint8_t)(no + (is == 0u));
            first = (uint8_t)(first + ((w == PURR_FILTERED_NONE) & (s == 1u)));
            yet = (uint8_t)(yet + (((w == 0u) & (is != 0u)) | ((w >= PURR_FILTERED_NEW) & (s == 1u))));
        }
        f->left_out += no;
        f->named += first;
        if (!yet) continue;
        turned_room(f, yet);
        for (uint32_t i = from; i < to; i++) {
            if (says[i] && (!was[i] || (was[i] >= PURR_FILTERED_NEW && says[i] != PURR_FILTERED_NONE))) f->turned_to[f->turned++] = now[i];
        }
    }
}
