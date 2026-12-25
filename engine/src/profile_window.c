#include "purr/profile_window.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/page.h"

// The reads of the seconds kept, the one a clear left and the one that comes, with room for the clock's rounding
enum { READS = 68, STILL = 2, TABLES = 2 }; // So many reads one after another with no tick are a pause
#define ROUNDING 1e-6 // The clock is a sum of frames: fifteen of a sixtieth are a hair under a quarter second

typedef struct kept_row {
    double ms;
    uint64_t runs, revision;
} kept_row;

typedef struct kept_read {
    double at;       // Seconds measured until it
    uint64_t frames; // ...and frames
    uint32_t ticks, ticks_again, rollbacks;
    double systems_ms, after_ms, again_ms, rollback_ms;
    uint32_t counts[TABLES]; // The systems' rows, then the views'
    uint64_t revisions[TABLES];
    kept_row *rows;
    uint32_t room;
} kept_read;

typedef struct window_state {
    kept_read reads[READS]; // The oldest first; those past `count` keep their rows' room
    uint32_t count;
    uint32_t number; // Another whenever what a span gives is
    double clock, read_at, cleared_at;
    uint64_t frames;
    uint32_t ticks_read; // As the last read had them, kept or not
    uint32_t still;      // Reads one after another in which no tick ran
    bool measuring;
    uint8_t *bytes;
    uint32_t size, room;
    struct row_span *rows; // A table's, while it's written
    uint32_t rows_room;
} window_state;

// What a row of a table added over a span
typedef struct row_span {
    double ms;
    uint64_t runs;
    uint32_t index;
} row_span;

static window_state *state(purr_profile_window *w)
{
    if (!w->state) w->state = purr_alloc_zeroed(1u, sizeof(window_state));
    return w->state;
}

static const purr_profile_times *table(const purr_profile *p, const uint32_t which)
{
    return which == 0u ? &p->systems : &p->views;
}

// The read at `index` goes, its rows' room to the end for another
static void drop(window_state *s, const uint32_t index)
{
    const kept_read gone = s->reads[index];
    memmove(&s->reads[index], &s->reads[index + 1u], (s->count - index - 1u) * sizeof *s->reads);
    s->reads[--s->count] = gone;
}

static void add(window_state *s, const purr_profile *p)
{
    if (s->count == READS) drop(s, s->reads[0].at == s->cleared_at ? 1u : 0u);
    kept_read *r = &s->reads[s->count++];
    r->at = s->clock;
    r->frames = s->frames;
    r->ticks = p->ticks;
    r->ticks_again = p->ticks_again;
    r->rollbacks = p->rollbacks;
    r->systems_ms = p->systems_ms;
    r->after_ms = p->changes_ms;
    r->again_ms = p->again_ms;
    r->rollback_ms = p->rollback_ms;
    const uint32_t rows = p->systems.count + p->views.count;
    if (rows > r->room) {
        r->rows = purr_realloc(r->rows, r->room * sizeof *r->rows, rows * sizeof *r->rows);
        r->room = rows;
    }
    uint32_t n = 0;
    for (uint32_t which = 0; which < TABLES; which++) {
        const purr_profile_times *t = table(p, which);
        r->counts[which] = t->count;
        r->revisions[which] = t->revision;
        for (uint32_t i = 0; i < t->count; i++) {
            r->rows[n++] = (kept_row){t->items[i].measured_ms, t->items[i].measurements, t->items[i].revision};
        }
    }
}

static void read_profile(window_state *s, const purr_profile *p)
{
    if (s->count && p->ticks == s->ticks_read) {
        // Once it's a pause, the read it began in goes too, which has some of its time: its ticks are the next one's
        if (++s->still == STILL) {
            if (s->count > 2u) s->count--;
            s->number++;
        }
        return;
    }
    s->ticks_read = p->ticks;
    if (s->count && s->still >= STILL) s->read_at = s->clock = s->reads[s->count - 1u].at + PURR_PROFILE_WINDOW_EVERY;
    s->still = 0u;
    if (s->count && p->ticks < s->reads[s->count - 1u].ticks) s->count = 0u; // Another match
    add(s, p);
    s->number++;
    if (s->count == 1u) s->cleared_at = s->clock;
    // The oldest go, but for the one a clear left, the first
    while (s->count > 2u) {
        const uint32_t oldest = s->reads[0].at == s->cleared_at ? 1u : 0u;
        if (s->clock - s->reads[oldest].at <= PURR_PROFILE_WINDOW_KEPT || oldest + 1u >= s->count) break;
        drop(s, oldest);
    }
}

void purr_profile_window_frame(purr_profile_window *w, const purr_profile *p, const double seconds)
{
    window_state *s = state(w);
    if (s->measuring) {
        s->clock += seconds;
        s->frames++;
    } else {
        s->measuring = true;
        s->number++;
    }
    if (s->count && s->clock - s->read_at < PURR_PROFILE_WINDOW_EVERY - ROUNDING) return;
    s->read_at = s->clock;
    read_profile(s, p);
}

void purr_profile_window_hold(purr_profile_window *w)
{
    window_state *s = w->state;
    if (!s || !s->measuring) return;
    s->measuring = false;
    s->number++;
}

void purr_profile_window_clear(purr_profile_window *w)
{
    window_state *s = w->state;
    if (!s || !s->count) return;
    while (s->count > 1u) drop(s, 0u);
    s->cleared_at = s->reads[0].at;
    s->number++;
}

void purr_profile_window_free(purr_profile_window *w)
{
    window_state *s = w->state;
    if (!s) return;
    for (uint32_t i = 0; i < READS; i++) free(s->reads[i].rows);
    free(s->bytes);
    free(s->rows);
    free(s);
    w->state = NULL;
}

// ---------------------------------------------------------------------------
// A span, written as the embed's header lays it out

static void put(window_state *s, const void *bytes, const uint32_t n)
{
    if (s->room - s->size < n) {
        uint32_t room = s->room ? s->room : 4096u;
        while (room - s->size < n) room *= 2u;
        s->bytes = purr_realloc(s->bytes, s->room, room);
        s->room = room;
    }
    memcpy(s->bytes + s->size, bytes, n);
    s->size += n;
}

static void put_u32(window_state *s, const uint32_t n)
{
    put(s, &n, sizeof n);
}

static void put_f64(window_state *s, const double n)
{
    put(s, &n, sizeof n);
}

static void put_text(window_state *s, const char *text)
{
    const size_t length = text ? strlen(text) : 0u;
    const uint16_t n = (uint16_t)(length > UINT16_MAX ? UINT16_MAX : length);
    put(s, &n, sizeof n);
    if (n) put(s, text, n);
}

typedef struct words {
    char text[32];
} words;

// Milliseconds, as precise as they are small
static words ms_text(const double ms)
{
    words w;
    snprintf(w.text, sizeof w.text, "%.*f", ms >= 10.0 ? 1 : ms >= 1.0 ? 2 : 3, ms);
    return w;
}

static words count_text(const double n)
{
    words w;
    snprintf(w.text, sizeof w.text, "%.*f", n < 10.0 ? 2 : 0, n);
    return w;
}

// The newest read as far back as `seconds` before the last, or the one the clear left; NULL where that's the last
static const kept_read *before(const window_state *s, const double seconds)
{
    if (s->count < 2u) return NULL;
    const kept_read *last = &s->reads[s->count - 1u], *found = &s->reads[0];
    const double from = seconds > 0.0 ? last->at - seconds + ROUNDING : s->cleared_at;
    for (const kept_read *r = s->reads; r < last; r++) {
        if (r->at <= from) found = r;
    }
    return found;
}

// What the row at `index` of a table added since `then`. One of another declaration, or of another table, counts from
// nothing: a table's rows begin their revisions again
static row_span since(const kept_read *now, const kept_read *then, const uint32_t which, const uint32_t index)
{
    const kept_row *a = &now->rows[(which ? now->counts[0] : 0u) + index];
    row_span ran = {a->ms, a->runs, index};
    if (now->revisions[which] != then->revisions[which] || index >= then->counts[which]) return ran;
    const kept_row *b = &then->rows[(which ? then->counts[0] : 0u) + index];
    if (a->revision != b->revision || a->runs < b->runs) return ran;
    ran.ms -= b->ms;
    ran.runs -= b->runs;
    return ran;
}

// Slowest first, and among equals the order they run in
static int slower(const void *a, const void *b)
{
    const row_span *x = a, *y = b;
    if (x->ms != y->ms) return x->ms > y->ms ? -1 : 1;
    return x->index < y->index ? -1 : 1;
}

static void put_rows(window_state *s, const purr_profile *p, const kept_read *now, const kept_read *then, const uint32_t which,
                     const double per)
{
    const purr_profile_times *t = table(p, which);
    const uint32_t first = which ? now->counts[0] : 0u;
    if (now->counts[which] > s->rows_room) {
        s->rows = purr_realloc(s->rows, s->rows_room * sizeof *s->rows, now->counts[which] * sizeof *s->rows);
        s->rows_room = now->counts[which];
    }
    double all = 0.0;
    uint32_t count = 0;
    for (uint32_t i = 0; i < now->counts[which]; i++) {
        // A build that came since the read has other rows in these places, until the next one
        if (i >= t->count || t->revision != now->revisions[which] || t->items[i].revision != now->rows[first + i].revision) continue;
        s->rows[count] = since(now, then, which, i);
        all += s->rows[count++].ms;
    }
    if (count) qsort(s->rows, count, sizeof *s->rows, slower);
    put_u32(s, count);
    for (uint32_t i = 0; i < count; i++) {
        const row_span *ran = &s->rows[i];
        const purr_profile_time *row = &t->items[ran->index];
        const double share = all > 0.0 ? ran->ms / all : 0.0;
        words percent;
        snprintf(percent.text, sizeof percent.text, "%.1f", share * 100.0);
        put_f64(s, ran->ms / per);
        put_f64(s, share);
        put_u32(s, row->source.line);
        put_u32(s, row->source.column);
        put_text(s, row->source.name ? row->source.name : row->name);
        put_text(s, row->source.file);
        put_text(s, ms_text(ran->ms / per).text);
        put_text(s, percent.text);
        put_text(s, ms_text(ran->runs ? ran->ms / (double)ran->runs : 0.0).text);
        put_text(s, ms_text(row->ms).text);
        put_text(s, count_text((double)ran->runs / per).text);
    }
}

// The summary's lines: what a tick took, and what a client's rollbacks cost
static void put_summary(window_state *s, const kept_read *now, const kept_read *then)
{
    const double seconds = now->at - then->at > 0.0 ? now->at - then->at : 1.0;
    const uint32_t ticks = now->ticks - then->ticks, again = now->ticks_again - then->ticks_again;
    const uint32_t rollbacks = now->rollbacks - then->rollbacks;
    const double systems = now->systems_ms - then->systems_ms, after = now->after_ms - then->after_ms;
    char line[256] = "No tick ran.";
    if (ticks) {
        // The ones run again are among the ticks, and said apart: the rest are as many a second as the match's rate
        snprintf(line, sizeof line, "%.0f ticks a second, %s ms a tick: systems %s ms, then %s ms for adds, removes, handlers and tasks",
                 (double)(ticks - again) / seconds, ms_text((systems + after) / ticks).text, ms_text(systems / ticks).text,
                 ms_text(after / ticks).text);
    }
    put_text(s, line);
    snprintf(line, sizeof line, "%s", ticks ? "Rollbacks: none" : "");
    if (ticks && rollbacks) {
        // Their part of the simulation's time: that is the ticks run once, and the whole of the rollbacks the others ran in
        const double ms = now->rollback_ms - then->rollback_ms, all = systems + after - (now->again_ms - then->again_ms) + ms;
        snprintf(line, sizeof line,
                 "Rollbacks: %.1f a second, %s ms each to run %.1f ticks again. Together %s ms a second, %.0f%% of the simulation's time",
                 rollbacks / seconds, ms_text(ms / rollbacks).text, (double)again / rollbacks, ms_text(ms / seconds).text,
                 all > 0.0 ? ms / all * 100.0 : 0.0);
    }
    put_text(s, line);
}

static double bar(const kept_read *a, const kept_read *b)
{
    return b->ticks > a->ticks ? (b->systems_ms - a->systems_ms + b->after_ms - a->after_ms) / (b->ticks - a->ticks) : 0.0;
}

const uint8_t *purr_profile_window_of(purr_profile_window *w, const purr_profile *p, const double seconds, uint32_t *size)
{
    if (size) *size = 0u;
    window_state *s = w->state;
    const kept_read *then = s ? before(s, seconds) : NULL;
    if (!then) return NULL;
    const kept_read *now = &s->reads[s->count - 1u];
    const uint32_t ticks = now->ticks - then->ticks;
    const uint64_t frames = now->frames - then->frames;
    s->size = 0u;
    put_u32(s, 1u); // The layout's version
    put_u32(s, s->number);
    put_u32(s, !s->measuring ? 2u : s->still >= STILL ? 1u : 0u);
    put_u32(s, ticks);
    put_u32(s, now->ticks_again - then->ticks_again);
    put_u32(s, now->rollbacks - then->rollbacks);
    put_u32(s, (uint32_t)frames);
    put_f64(s, now->at - then->at);
    put_f64(s, now->systems_ms - then->systems_ms);
    put_f64(s, now->after_ms - then->after_ms);
    put_f64(s, now->again_ms - then->again_ms);
    put_f64(s, now->rollback_ms - then->rollback_ms);
    put_summary(s, now, then);
    double most = 0.0;
    for (uint32_t i = 1; i < s->count; i++) {
        const double b = bar(&s->reads[i - 1u], &s->reads[i]);
        if (b > most) most = b;
    }
    char line[64];
    snprintf(line, sizeof line, "Highest bar: %s ms a tick", ms_text(most).text);
    put_text(s, line);
    put_u32(s, s->count - 1u);
    for (uint32_t i = 1; i < s->count; i++) put_f64(s, bar(&s->reads[i - 1u], &s->reads[i]));
    put_rows(s, p, now, then, 0u, ticks ? (double)ticks : 1.0);
    put_rows(s, p, now, then, 1u, frames ? (double)frames : 1.0);
    if (size) *size = s->size;
    return s->bytes;
}
