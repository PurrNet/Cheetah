#include "purr/debug.h"

#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// See purr/debug.h.

// Set as a host starts or loads a library, before anything logs
static void (*log_heard)(int kind, const char *text, const char *file, int line);

void purr_debug_log_to(void (*heard)(int kind, const char *text, const char *file, int line))
{
    log_heard = heard;
}

static void said(const int kind, const char *text, const char *file, const int line)
{
#ifndef PURR_REPLAY_REACTOR
    fprintf(stderr, "%s\n", text ? text : "");
    fflush(stderr);
#endif
    const bool placed = file && file[0];
    if (log_heard) log_heard(kind, text ? text : "", placed ? file : NULL, placed ? line : 0);
}

void purr_debug_log_at(const char *text, const char *file, const int line)
{
    said(PURR_DEBUG_LOG, text, file, line);
}

void purr_debug_log(const char *text)
{
    purr_debug_log_at(text, NULL, 0);
}

// The sites purr_debug_missed has said, by their text, file and line (not their addresses: one site can be written
// in two places, a put-off change's row and its run, as two constants): an open-addressed table, grown at half full,
// behind a spin lock. Only a miss comes here, so nothing of it is on a use that finds its entity
typedef struct {
    const char *text;
    const char *file;
    int line;
} missed_site;

static struct {
    atomic_flag busy;
    missed_site *sites;
    uint32_t capacity, count;
} missed = {.busy = ATOMIC_FLAG_INIT};

static uint64_t missed_hash(const char *text, uint64_t h)
{
    for (; text && *text; text++) h = (h ^ (uint8_t)*text) * 0x100000001B3ull;
    return h;
}

static bool missed_same(const missed_site a, const missed_site b)
{
    if (a.line != b.line || strcmp(a.text, b.text) != 0) return false;
    return a.file == b.file || (a.file && b.file && strcmp(a.file, b.file) == 0);
}

static uint32_t missed_slot(const missed_site *sites, const uint32_t capacity, const missed_site site)
{
    const uint64_t h = missed_hash(site.file, missed_hash(site.text, 0xCBF29CE484222325ull)) ^ (uint32_t)site.line;
    uint32_t at = (uint32_t)((h * 0x9E3779B97F4A7C15ull) >> 32) & (capacity - 1u);
    while (sites[at].text && !missed_same(sites[at], site)) at = (at + 1u) & (capacity - 1u);
    return at;
}

// Whether `site` is new, adding it (its text copied where it won't outlive the call); true too where there's no room to
// keep it, so it's said rather than lost
static bool missed_first(const missed_site site, const bool copied)
{
    if (!site.text) return true;
    while (atomic_flag_test_and_set_explicit(&missed.busy, memory_order_acquire)) {
    }
    bool first = true;
    if ((missed.count + 1u) * 2u > missed.capacity) {
        const uint32_t capacity = missed.capacity ? missed.capacity * 2u : 64u;
        missed_site *grown = calloc(capacity, sizeof *grown);
        if (grown) {
            for (uint32_t i = 0; i < missed.capacity; i++) {
                if (missed.sites[i].text) grown[missed_slot(grown, capacity, missed.sites[i])] = missed.sites[i];
            }
            free(missed.sites);
            missed.sites = grown;
            missed.capacity = capacity;
        }
    }
    if ((missed.count + 1u) * 2u <= missed.capacity) {
        const uint32_t at = missed_slot(missed.sites, missed.capacity, site);
        first = !missed.sites[at].text;
        missed_site kept = site;
        if (first && copied) {
            const size_t size = strlen(site.text) + 1;
            char *own = malloc(size);
            if (own) memcpy(own, site.text, size);
            kept.text = own;
        }
        if (first && kept.text) {
            missed.sites[at] = kept;
            missed.count++;
        }
    }
    atomic_flag_clear_explicit(&missed.busy, memory_order_release);
    return first;
}

bool purr_debug_missed(const char *text, const char *file, const int line)
{
    if (missed_first((missed_site){text, file, line}, false)) said(PURR_DEBUG_ERROR, text, file, line);
    return false;
}

void purr_debug_error_at(const char *text, const char *file, const int line)
{
    if (missed_first((missed_site){text, file, line}, true)) said(PURR_DEBUG_ERROR, text, file, line);
}

void purr_debug_error_once(const char *key, const char *text)
{
    if (missed_first((missed_site){key, NULL, 0}, true)) said(PURR_DEBUG_ERROR, text, NULL, 0);
}

void purr_debug_assert(const bool ok, const char *source, const char *file, const int line, const char *message)
{
    if (ok) return;
    fprintf(stderr, "purr: assertion failed at %s:%d: %s\n", file, line, source);
    if (message && message[0]) fprintf(stderr, "  %s\n", message);
    fflush(stderr);
    abort();
}
