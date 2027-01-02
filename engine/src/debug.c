#if !defined(_WIN32) && !defined(__wasm__)
#define _POSIX_C_SOURCE 200809L // fileno and flockfile, under strict C
#endif

#include "purr/debug.h"
#include "purr/endless.h"

#include <stdarg.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#elif !defined(__wasm__)
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#endif

// See purr/debug.h.

// Set as a host starts or loads a library, before anything logs
static void (*log_heard)(int kind, const char *text, const char *file, int line);

void purr_debug_log_to(void (*heard)(int kind, const char *text, const char *file, int line))
{
    log_heard = heard;
}

// Past the stream's buffer
static void write_whole(FILE *stream, const char *text, const size_t size)
{
    fflush(stream); // What it holds was said before this
#if defined(_WIN32)
    // Other threads' lines wait until it's all in: MinGW's `fprintf` writes a letter at a time under this lock
    _lock_file(stream);
    // With a \r before each \n where the stream itself writes one, which the log's doesn't (platform/src/log.c). Only setting a
    // stream's mode tells what it was
    const int mode = _setmode(_fileno(stream), _O_BINARY);
    if (mode != -1) _setmode(_fileno(stream), mode);
    size_t lines = 0, n = 0;
    for (size_t i = 0; i < size; i++) lines += text[i] == '\n';
    char *const out = malloc(size + lines + 1u);
    if (!out) {
        fwrite(text, 1, size, stream); // Not whole, but said
        fflush(stream);
        _unlock_file(stream);
        return;
    }
    for (size_t i = 0; i < size; i++) {
        if (text[i] == '\n' && mode != _O_BINARY) out[n++] = '\r';
        out[n++] = text[i];
    }
    const HANDLE to = (HANDLE)_get_osfhandle(_fileno(stream));
    DWORD wrote = 0;
    for (size_t at = 0; at < n && to != INVALID_HANDLE_VALUE; at += wrote) {
        if (!WriteFile(to, out + at, (DWORD)(n - at), &wrote, NULL) || !wrote) break;
    }
    _unlock_file(stream);
    free(out);
#elif defined(__wasm__)
    fwrite(text, 1, size, stream);
    fflush(stream);
#else
    // A full pipe takes a long text in parts, so other threads and processes wait until it's all in (but not on macOS, which can't
    // lock a pipe)
    flockfile(stderr);
    const int to = fileno(stream);
    struct flock whole = {.l_type = F_WRLCK, .l_whence = SEEK_SET};
    const bool locked = fcntl(to, F_SETLKW, &whole) == 0;
    for (size_t at = 0; at < size;) {
        const ssize_t wrote = write(to, text + at, size - at);
        if (wrote > 0) at += (size_t)wrote;
        else if (errno != EINTR) break;
    }
    whole.l_type = F_UNLCK;
    if (locked) fcntl(to, F_SETLK, &whole);
    funlockfile(stderr);
#endif
}

static void print_values(FILE *stream, const char *format, va_list values) __attribute__((format(printf, 2, 0)));

static void print_values(FILE *stream, const char *format, va_list values)
{
    char line[1024], *longer = NULL;
    va_list again;
    va_copy(again, values);
    int size = vsnprintf(line, sizeof line, format, values);
    if (size >= (int)sizeof line) {
        longer = malloc((size_t)size + 1u);
        if (longer) vsnprintf(longer, (size_t)size + 1u, format, again);
        else {
            vfprintf(stream, format, again); // Not whole, but said
            size = 0;
        }
    }
    va_end(again);
    if (size > 0) write_whole(stream, longer ? longer : line, (size_t)size);
    free(longer);
}

void purr_debug_print(const char *format, ...)
{
    va_list values;
    va_start(values, format);
    print_values(stderr, format, values);
    va_end(values);
}

void purr_debug_answer(const char *text, const size_t size)
{
    write_whole(stdout, text, size);
}

static void tell_listener(const int kind, const char *text, const char *file, const int line)
{
    const bool placed = file && file[0];
    if (log_heard) log_heard(kind, text ? text : "", placed ? file : NULL, placed ? line : 0);
}

static void said(const int kind, const char *text, const char *file, const int line)
{
#ifndef PURR_REPLAY_REACTOR
    purr_debug_print("%s\n", text ? text : "");
#endif
    tell_listener(kind, text, file, line);
}

#ifndef PURR_REPLAY_REACTOR
// A page's `print` is given stdout, and its `printErr` stderr (platform/web/purr.js). The log has one kind of line, so a
// front end starts an error with "Error: " (a LogError, a push_error, a console.error), and what it says itself with "Purr: "
static FILE *log_stream(const char *text)
{
#if defined(__wasm__)
    if (strncmp(text, "Error: ", 7) != 0 && strncmp(text, "Purr: ", 6) != 0) return stdout;
#else
    (void)text;
#endif
    return stderr;
}

static void print_to(FILE *stream, const char *format, ...) __attribute__((format(printf, 2, 3)));

static void print_to(FILE *stream, const char *format, ...)
{
    va_list values;
    va_start(values, format);
    print_values(stream, format, values);
    va_end(values);
}
#endif

void purr_debug_log_at(const char *text, const char *file, const int line)
{
#ifndef PURR_REPLAY_REACTOR
    print_to(log_stream(text ? text : ""), "%s\n", text ? text : "");
#endif
    tell_listener(PURR_DEBUG_LOG, text, file, line);
}

void purr_debug_own_log_at(const char *text, const char *file, const int line)
{
    said(PURR_DEBUG_LOG, text, file, line);
}

void purr_debug_log(const char *text)
{
    purr_debug_own_log_at(text, NULL, 0);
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

void purr_debug_error(const char *text, const char *file, const int line)
{
    said(PURR_DEBUG_ERROR, text, file, line);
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
    if (ok || purr_endless_rounds() != PURR_ENDLESS_ROUNDS) return; // What's left of a tick whose endless code was left: that is the error
    const bool more = message && message[0];
    purr_debug_print("purr: assertion failed at %s:%d: %s\n%s%s%s", file, line, source, more ? "  " : "", more ? message : "", more ? "\n" : "");
    abort();
}
