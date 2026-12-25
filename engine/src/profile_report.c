#include "purr/profile_report.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "purr/page.h"

enum { CPU = PURR_FRAME_PARTS, ALONGSIDE, METRICS, GROUPS = 3, INDEX_SIZE = PURR_PROFILE_REPORT_ROWS * 2u };

typedef struct distribution {
    uint64_t count;
    double total, min, max;
    double samples[PURR_PROFILE_REPORT_SAMPLES];
} distribution;

// What a row's sources had taken by some moment of the frame `serial`
typedef struct report_mark {
    uint64_t serial, count, table_revision, row_revision;
    double ms;
} report_mark;

typedef struct report_row {
    purr_profile_source source;
    uint32_t group;
    uint64_t hash, calls, frames;
    report_mark before, after;
    double total_ms, max_frame_ms;
} report_row;

typedef struct report_state {
    distribution metrics[METRICS];
    report_row *rows;
    uint32_t *index;
    uint32_t count, source_bytes, first, last;
    uint64_t frames, dropped, began, mark, serial;
    uint64_t ticks;
    uint32_t before_ticks;
    double before_systems, before_changes, systems_ms, changes_ms;
    double frame_parts[PURR_FRAME_PARTS];
} report_state;

static report_state *state(purr_profile_report *r)
{
    if (!r->state) {
        report_state *s = purr_alloc(sizeof *s);
        memset(s, 0, sizeof *s);
        s->rows = purr_alloc(PURR_PROFILE_REPORT_ROWS * sizeof *s->rows);
        s->index = purr_alloc(INDEX_SIZE * sizeof *s->index);
        memset(s->index, 0, INDEX_SIZE * sizeof *s->index);
        r->state = s;
    }
    return r->state;
}

static uint64_t mix(uint64_t n)
{
    n = (n ^ (n >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    n = (n ^ (n >> 27)) * UINT64_C(0x94d049bb133111eb);
    return n ^ (n >> 31);
}

static void sample(distribution *d, const double ms)
{
    if (!(ms >= 0.0) || !isfinite(ms)) return;
    if (!d->count || ms < d->min) d->min = ms;
    if (!d->count || ms > d->max) d->max = ms;
    d->total += ms;
    const uint64_t n = ++d->count;
    // Deterministic reservoir, independent of the game's RNG. Exact for short
    // captures; bounded uniformly sampled estimates for longer ones.
    const uint64_t at = n <= PURR_PROFILE_REPORT_SAMPLES ? n - 1u : mix(n) % n;
    if (at < PURR_PROFILE_REPORT_SAMPLES) d->samples[at] = ms;
}

static uint64_t hash_text(uint64_t hash, const char *text)
{
    for (const unsigned char *p = (const unsigned char *)(text ? text : ""); *p; p++) hash = (hash ^ *p) * UINT64_C(1099511628211);
    return (hash ^ 255u) * UINT64_C(1099511628211);
}

static bool equal_text(const char *a, const char *b)
{
    return strcmp(a ? a : "", b ? b : "") == 0;
}

static report_row *row_for(report_state *s, const uint32_t group, const purr_profile_time *t)
{
    const char *name = t->source.name ? t->source.name : t->name;
    const char *file = t->source.file;
    uint64_t hash = hash_text(hash_text(UINT64_C(14695981039346656037), name), file);
    hash = mix(hash ^ ((uint64_t)t->source.line << 32) ^ t->source.column ^ ((uint64_t)group << 60));
    uint32_t slot = (uint32_t)hash & (INDEX_SIZE - 1u);
    while (s->index[slot]) {
        report_row *r = &s->rows[s->index[slot] - 1u];
        if (r->hash == hash && r->group == group && r->source.line == t->source.line &&
            r->source.column == t->source.column && equal_text(r->source.name, name) && equal_text(r->source.file, file)) return r;
        slot = (slot + 1u) & (INDEX_SIZE - 1u);
    }
    const size_t name_bytes = strlen(name) + 1u, file_bytes = file ? strlen(file) + 1u : 0u;
    if (s->count == PURR_PROFILE_REPORT_ROWS || name_bytes > PURR_PROFILE_REPORT_SOURCE_BYTES - s->source_bytes ||
        file_bytes > PURR_PROFILE_REPORT_SOURCE_BYTES - s->source_bytes - name_bytes) {
        s->dropped++;
        return NULL;
    }
    report_row *r = &s->rows[s->count];
    *r = (report_row){.group = group, .hash = hash};
    char *copy = purr_alloc(name_bytes + file_bytes);
    memcpy(copy, name, name_bytes);
    if (file_bytes) memcpy(copy + name_bytes, file, file_bytes);
    r->source = (purr_profile_source){copy, file_bytes ? copy + name_bytes : NULL, t->source.line, t->source.column};
    s->source_bytes += (uint32_t)(name_bytes + file_bytes);
    s->index[slot] = ++s->count;
    return r;
}

static void collect(report_state *s, const purr_profile *p, const bool before)
{
    if (!p) return;
    const purr_profile_times *groups[GROUPS] = {&p->systems, &p->views, &p->workers};
    for (uint32_t g = 0; g < GROUPS; g++) {
        for (uint32_t i = 0; i < groups[g]->count; i++) {
            const purr_profile_time *t = &groups[g]->items[i];
            if (!t->measurements && !t->source.name) continue;
            report_row *r = row_for(s, g, t);
            if (!r) continue;
            // Several of the group may have one source (a method lowered for its class and again for one derived from it):
            // they are one row, and what they took is added up
            report_mark *const mark = before ? &r->before : &r->after;
            if (mark->serial != s->serial) *mark = (report_mark){.serial = s->serial, .table_revision = groups[g]->revision};
            mark->count += t->measurements;
            mark->ms += t->measured_ms;
            mark->row_revision += t->revision;
        }
    }
    for (uint32_t i = 0; !before && i < s->count; i++) {
        report_row *r = &s->rows[i];
        const report_mark *const was = &r->before, *const now = &r->after;
        if (now->serial != s->serial) continue;
        const bool same = was->serial == s->serial && was->table_revision == now->table_revision && was->row_revision == now->row_revision
            && now->count >= was->count && now->ms >= was->ms;
        const uint64_t calls = now->count - (same ? was->count : 0u);
        const double ms = now->ms - (same ? was->ms : 0.0);
        if (!calls) continue;
        r->calls += calls;
        r->frames++;
        r->total_ms += ms;
        if (ms > r->max_frame_ms) r->max_frame_ms = ms;
    }
}

void purr_profile_report_begin(purr_profile_report *r, const purr_profile *p, const uint32_t frame)
{
    report_state *s = state(r);
    s->serial++;
    collect(s, p, true);
    s->before_ticks = p ? p->ticks : 0u;
    s->before_systems = p ? p->systems_ms : 0.0;
    s->before_changes = p ? p->changes_ms : 0.0;
    memset(s->frame_parts, 0, sizeof s->frame_parts);
    if (!s->frames) s->first = frame;
    s->last = frame;
    s->began = s->mark = purr_time_now_ns();
}

void purr_profile_report_mark(purr_profile_report *r, const purr_frame_part part)
{
    report_state *s = r->state;
    if (!s || !s->began || (uint32_t)part >= PURR_FRAME_PARTS) return;
    const uint64_t now = purr_time_now_ns();
    s->frame_parts[part] += now > s->mark ? (double)(now - s->mark) * 1e-6 : 0.0;
    s->mark = now;
}

void purr_profile_report_end(purr_profile_report *r, const purr_profile *p)
{
    report_state *s = r->state;
    if (!s || !s->began) return;
    purr_profile_report_mark(r, PURR_FRAME_OTHER);
    sample(&s->metrics[CPU], s->mark > s->began ? (double)(s->mark - s->began) * 1e-6 : 0.0);
    for (uint32_t i = 0; i < PURR_FRAME_PARTS; i++) sample(&s->metrics[i], s->frame_parts[i]);
    collect(s, p, false);
    if (p) {
        s->ticks += p->ticks >= s->before_ticks ? p->ticks - s->before_ticks : p->ticks;
        s->systems_ms += p->systems_ms >= s->before_systems ? p->systems_ms - s->before_systems : p->systems_ms;
        s->changes_ms += p->changes_ms >= s->before_changes ? p->changes_ms - s->before_changes : p->changes_ms;
    }
    s->frames++;
    s->began = 0;
}

void purr_profile_report_alongside(purr_profile_report *r, const double ms)
{
    sample(&state(r)->metrics[ALONGSIDE], ms);
}

static void string(FILE *f, const char *s)
{
    if (!s) { fputs("null", f); return; }
    fputc('"', f);
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p == '"' || *p == '\\') { fputc('\\', f); fputc(*p, f); }
        else if (*p < 32u) fprintf(f, "\\u%04x", (unsigned)*p);
        else fputc(*p, f);
    }
    fputc('"', f);
}

static void source(FILE *f, const purr_profile_source *s)
{
    fputs("{\"name\":", f); string(f, s->name);
    fputs(",\"file\":", f); string(f, s->file && s->file[0] ? s->file : NULL);
    fprintf(f, ",\"line\":%u,\"column\":%u}", (unsigned)s->line, (unsigned)s->column);
}

static int compare(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static void distribution_json(FILE *f, const distribution *d)
{
    const uint32_t n = (uint32_t)(d->count < PURR_PROFILE_REPORT_SAMPLES ? d->count : PURR_PROFILE_REPORT_SAMPLES);
    fprintf(f, "{\"samples\":%llu,\"total_ms\":%.9g,\"mean_ms\":", (unsigned long long)d->count, d->total);
    if (n) {
        double *sorted = purr_alloc(n * sizeof *sorted);
        memcpy(sorted, d->samples, n * sizeof *sorted);
        qsort(sorted, n, sizeof *sorted, compare);
        fprintf(f, "%.9g,\"min_ms\":%.9g,\"max_ms\":%.9g,\"p50_ms\":%.9g,\"p95_ms\":%.9g",
                d->total / (double)d->count, d->min, d->max, sorted[(n - 1u) / 2u], sorted[(n * 95u + 99u) / 100u - 1u]);
        free(sorted);
    } else fputs("null,\"min_ms\":null,\"max_ms\":null,\"p50_ms\":null,\"p95_ms\":null", f);
    fprintf(f, ",\"quantile_samples\":%u,\"quantiles_estimated\":%s}", (unsigned)n,
            d->count > PURR_PROFILE_REPORT_SAMPLES ? "true" : "false");
}

bool purr_profile_report_write(const purr_profile_report *r, FILE *out, const purr_profile_report_info *info)
{
    const report_state *s = r->state;
    // No measured frame is a valid, explicitly empty report (warmup may use
    // the entire run). Allocate no persistent capture just to write it.
    if (!s) {
        purr_profile_report empty = {0};
        state(&empty);
        const bool ok = purr_profile_report_write(&empty, out, info);
        purr_profile_report_free(&empty);
        return ok;
    }
    fputs("{\n\"schema\":\"purr.profile\",\"version\":1,\n\"metadata\":{\"title\":", out); string(out, info->title);
    fputs(",\"compiler\":", out); string(out, info->compiler);
    fputs(",\"executable_sha256\":", out); string(out, info->executable_sha256);
    fprintf(out, ",\"layout_hash\":\"%016llx\",\"simulation_id\":", (unsigned long long)info->layout_hash);
    if (info->simulation) {
        fputc('"', out);
        for (uint32_t i = 0; i < 32u; i++) fprintf(out, "%02x", (unsigned)info->simulation[i]);
        fputc('"', out);
    } else fputs("null", out);
    fprintf(out, ",\"optimized\":%s,\"sanitized\":%s,\"threads\":%u,\"player\":%u,\"players\":%u,"
                 "\"width\":%u,\"height\":%u,\"scale\":[%.9g,%.9g],\"exit_code\":%d},\n",
            info->optimized ? "true" : "false", info->sanitized ? "true" : "false", (unsigned)info->threads,
            (unsigned)info->player, (unsigned)info->players, (unsigned)info->width, (unsigned)info->height,
            (double)info->scale_x, (double)info->scale_y, info->exit_code);
    fprintf(out, "\"frames\":{\"total\":%u,\"warmup_requested\":%u,\"measured\":%llu,\"first\":%u,\"last\":%u},\n",
            (unsigned)info->total_frames, (unsigned)info->warmup, (unsigned long long)s->frames, (unsigned)s->first, (unsigned)s->last);
    fputs("\"cpu_work\":", out); distribution_json(out, &s->metrics[CPU]);
    fputs(",\n\"cpu_phases\":{", out);
    const char *names[PURR_FRAME_PARTS] = {"input", "match", "views", "other"};
    for (uint32_t i = 0; i < PURR_FRAME_PARTS; i++) {
        if (i) fputc(',', out);
        string(out, names[i]); fputc(':', out); distribution_json(out, &s->metrics[i]);
    }
    fputs("},\n", out);
    fprintf(out, "\"ticks\":{\"count\":%llu,\"systems_ms\":%.9g,\"changes_events_tasks_ms\":%.9g},\n",
            (unsigned long long)s->ticks, s->systems_ms, s->changes_ms);
    fputs("\"ticks_alongside\":", out); distribution_json(out, &s->metrics[ALONGSIDE]); fputs(",\n", out);
    for (uint32_t g = 0; g < GROUPS; g++) {
        const char *groups[GROUPS] = {"systems", "views", "workers"};
        string(out, groups[g]); fputs(":[", out);
        bool comma = false;
        for (uint32_t i = 0; i < s->count; i++) {
            const report_row *row = &s->rows[i];
            if (row->group != g || !row->calls) continue;
            if (comma) fputc(',', out);
            comma = true;
            fputs("{\"source\":", out); source(out, &row->source);
            fprintf(out, ",\"calls\":%llu,\"frames\":%llu,\"total_ms\":%.9g,\"mean_call_ms\":%.9g,\"mean_frame_ms\":%.9g,\"max_frame_ms\":%.9g}",
                    (unsigned long long)row->calls, (unsigned long long)row->frames, row->total_ms,
                    row->total_ms / (double)row->calls, s->frames ? row->total_ms / (double)s->frames : 0.0, row->max_frame_ms);
        }
        fputs("],\n", out);
    }
    fprintf(out, "\"limits\":{\"dropped_timing_observations\":%llu},\n", (unsigned long long)s->dropped);
    fputs("\"semantics\":{\"cpu_work\":\"Host callback wall time; excludes interactive waits and report collection. Includes instrumentation. Not display FPS.\","
          "\"ticks_alongside\":\"Each tick that ran beside a frame (the ticksAlongsideViews setting, --ticks-alongside): its systems, changes, handlers and hash, on the threads' leading thread, from start to end. It overlaps the frames it ran beside and is in no cpu_phases part: cpu_phases.match is then what beginning and ending ticks took the frame's thread, and any wait for one that hadn't ended.\","
          "\"systems\":\"Elapsed first-job-start to last-job-end; overlapping systems must not be summed as CPU work.\","
          "\"workers\":\"Completed-job queue, compute and copy intervals; may overlap frames.\","
          "\"quantiles\":\"Exact nearest-rank quantiles through 4096 samples, then deterministic reservoir estimates; totals, means and maxima cover all observations.\"}\n}\n", out);
    return !ferror(out);
}

void purr_profile_report_free(purr_profile_report *r)
{
    report_state *s = r->state;
    if (s) {
        for (uint32_t i = 0; i < s->count; i++) free((void *)s->rows[i].source.name);
        free(s->rows);
        free(s->index);
        free(s);
    }
    *r = (purr_profile_report){0};
}
