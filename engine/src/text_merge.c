#include "purr/text_merge.h"

#include <stdlib.h>
#include <string.h>

// Each text is its lines, and a line a number that equal lines have in common. Base is matched with either side by the
// lines each has once (patience), and between those the same again. What stays unmatched was changed.

#define NONE UINT32_MAX

typedef struct text {
    const uint8_t *bytes;
    size_t *starts;  // Of each line, and the end after the last
    uint32_t *lines; // Their numbers
    uint32_t count;
} text;

typedef struct known { // A line by its number
    const uint8_t *bytes;
    size_t size;
} known;

typedef struct range {
    uint32_t a, a_end, b, b_end;
} range;

typedef struct scratch {
    uint32_t *in_a, *in_b, *at_b;           // By a line's number: how often a range has it, and where
    uint32_t *from_a, *from_b, *before, *ends; // The lines a range has once in both, and the longest run of them in order
    range *ranges;
} scratch;

static uint32_t count_lines(const uint8_t *bytes, const size_t size)
{
    uint32_t count = 0;
    for (size_t i = 0; i < size; i++) count += bytes[i] == '\n' || i + 1u == size;
    return count;
}

static bool split(text *t, const uint8_t *bytes, const size_t size)
{
    t->bytes = bytes;
    t->count = count_lines(bytes, size);
    t->starts = malloc(((size_t)t->count + 1u) * sizeof *t->starts);
    t->lines = malloc(((size_t)t->count + 1u) * sizeof *t->lines);
    if (!t->starts || !t->lines) return false;
    uint32_t line = 0;
    t->starts[0] = 0;
    for (size_t i = 0; i < size; i++) if (bytes[i] == '\n' || i + 1u == size) t->starts[++line] = i + 1u;
    return true;
}

static void number(text *t, known *lines, uint32_t *count, uint32_t *table, const uint32_t mask)
{
    for (uint32_t i = 0; i < t->count; i++) {
        const uint8_t *bytes = t->bytes + t->starts[i];
        const size_t size = t->starts[i + 1u] - t->starts[i];
        uint32_t hash = 2166136261u;
        for (size_t b = 0; b < size; b++) hash = (hash ^ bytes[b]) * 16777619u;
        uint32_t slot = (hash ^ hash >> 15) & mask;
        while (table[slot] != NONE && (lines[table[slot]].size != size || memcmp(lines[table[slot]].bytes, bytes, size) != 0)) {
            slot = (slot + 1u) & mask;
        }
        if (table[slot] == NONE) {
            table[slot] = *count;
            lines[(*count)++] = (known){bytes, size};
        }
        t->lines[i] = table[slot];
    }
}

// Which line of `b` each of `a` is, NONE for one that is gone. `to` has them all as NONE.
static void match(const text *a, const text *b, uint32_t *to, scratch *s)
{
    uint32_t waiting = 0;
    s->ranges[waiting++] = (range){0, a->count, 0, b->count};
    while (waiting) {
        range r = s->ranges[--waiting];
        while (r.a < r.a_end && r.b < r.b_end && a->lines[r.a] == b->lines[r.b]) to[r.a++] = r.b++;
        while (r.a < r.a_end && r.b < r.b_end && a->lines[r.a_end - 1u] == b->lines[r.b_end - 1u]) to[--r.a_end] = --r.b_end;
        if (r.a == r.a_end || r.b == r.b_end) continue;

        for (uint32_t i = r.a; i < r.a_end; i++) s->in_a[a->lines[i]]++;
        for (uint32_t i = r.b; i < r.b_end; i++) {
            s->in_b[b->lines[i]]++;
            s->at_b[b->lines[i]] = i;
        }
        uint32_t both = 0, longest = 0;
        for (uint32_t i = r.a; i < r.a_end; i++) {
            const uint32_t line = a->lines[i];
            if (s->in_a[line] != 1u || s->in_b[line] != 1u) continue;
            s->from_a[both] = i;
            s->from_b[both] = s->at_b[line];
            uint32_t low = 0, high = longest;
            while (low < high) {
                const uint32_t middle = (low + high) / 2u;
                if (s->from_b[s->ends[middle]] < s->from_b[both]) low = middle + 1u;
                else high = middle;
            }
            s->before[both] = low ? s->ends[low - 1u] : NONE;
            s->ends[low] = both++;
            if (low == longest) longest++;
        }
        for (uint32_t i = r.a; i < r.a_end; i++) s->in_a[a->lines[i]] = 0;
        for (uint32_t i = r.b; i < r.b_end; i++) s->in_b[b->lines[i]] = 0;
        if (!longest) continue;
        // From the last of them back: what is after each is a range of its own
        for (uint32_t at = s->ends[longest - 1u]; at != NONE; at = s->before[at]) {
            to[s->from_a[at]] = s->from_b[at];
            if (s->from_a[at] + 1u < r.a_end && s->from_b[at] + 1u < r.b_end) {
                s->ranges[waiting++] = (range){s->from_a[at] + 1u, r.a_end, s->from_b[at] + 1u, r.b_end};
            }
            r.a_end = s->from_a[at];
            r.b_end = s->from_b[at];
        }
        if (r.a < r.a_end && r.b < r.b_end) s->ranges[waiting++] = r;
    }
}

static bool same(const text *a, const uint32_t from_a, const uint32_t end_a, const text *b, const uint32_t from_b, const uint32_t end_b)
{
    return end_a - from_a == end_b - from_b && memcmp(a->lines + from_a, b->lines + from_b, (end_a - from_a) * sizeof *a->lines) == 0;
}

static uint8_t *append(uint8_t *out, const text *t, const uint32_t from, const uint32_t end)
{
    const size_t size = t->starts[end] - t->starts[from];
    if (size) memcpy(out, t->bytes + t->starts[from], size);
    return out + size;
}

uint8_t *purr_text_merge(const uint8_t *base, const size_t base_size, const uint8_t *mine, const size_t mine_size,
                         const uint8_t *theirs, const size_t theirs_size, size_t *size, bool *clean)
{
    *size = 0;
    *clean = true;
    text b = {0}, m = {0}, t = {0};
    uint8_t *out = NULL;
    known *lines = NULL;
    uint32_t *table = NULL, *in_mine = NULL, *in_theirs = NULL, *words = NULL;
    scratch s = {0};
    if (!split(&b, base, base_size) || !split(&m, mine, mine_size) || !split(&t, theirs, theirs_size)) goto end;

    const size_t total = (size_t)b.count + m.count + t.count + 1u;
    size_t slots = 16;
    while (slots < total * 2u) slots *= 2u;
    if (slots > UINT32_MAX / 2u) goto end;
    lines = malloc(total * sizeof *lines);
    table = malloc(slots * sizeof *table);
    in_mine = malloc(((size_t)b.count + 1u) * sizeof *in_mine);
    in_theirs = malloc(((size_t)b.count + 1u) * sizeof *in_theirs);
    words = calloc(total * 7u, sizeof *words);
    s.ranges = malloc(total * sizeof *s.ranges);
    out = malloc(base_size + mine_size + theirs_size + 1u);
    if (!lines || !table || !in_mine || !in_theirs || !words || !s.ranges || !out) {
        free(out);
        out = NULL;
        goto end;
    }
    s.in_a = words;
    s.in_b = words + total;
    s.at_b = words + total * 2u;
    s.from_a = words + total * 3u;
    s.from_b = words + total * 4u;
    s.before = words + total * 5u;
    s.ends = words + total * 6u;
    memset(table, 0xff, slots * sizeof *table);
    memset(in_mine, 0xff, ((size_t)b.count + 1u) * sizeof *in_mine);
    memset(in_theirs, 0xff, ((size_t)b.count + 1u) * sizeof *in_theirs);
    uint32_t count = 0;
    number(&b, lines, &count, table, (uint32_t)slots - 1u);
    number(&m, lines, &count, table, (uint32_t)slots - 1u);
    number(&t, lines, &count, table, (uint32_t)slots - 1u);
    match(&b, &m, in_mine, &s);
    match(&b, &t, in_theirs, &s);

    uint8_t *to = out;
    uint32_t at_b = 0, at_m = 0, at_t = 0;
    for (;;) {
        // Up to the next line of base that both still have, and that line
        uint32_t next = at_b;
        while (next < b.count && (in_mine[next] == NONE || in_theirs[next] == NONE)) next++;
        const bool last = next == b.count;
        const uint32_t end_m = last ? m.count : in_mine[next], end_t = last ? t.count : in_theirs[next];
        if (same(&b, at_b, next, &m, at_m, end_m)) {
            to = append(to, &t, at_t, end_t);
        } else {
            *clean = *clean && (same(&b, at_b, next, &t, at_t, end_t) || same(&m, at_m, end_m, &t, at_t, end_t));
            to = append(to, &m, at_m, end_m);
        }
        if (last) break;
        to = append(to, &b, next, next + 1u);
        at_b = next + 1u;
        at_m = end_m + 1u;
        at_t = end_t + 1u;
    }
    *size = (size_t)(to - out);
end:
    free(b.starts); free(b.lines); free(m.starts); free(m.lines); free(t.starts); free(t.lines);
    free(lines); free(table); free(in_mine); free(in_theirs); free(words); free(s.ranges);
    return out;
}
