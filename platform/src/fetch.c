// Web.Fetch on desktop and Android: a GET by http.c, on a thread of its own. The web has the page's fetch instead
// (purr.js).
//
// Each fetch runs on a thread of its own, since the frame can't wait for a
// network: the frame starts it (purr_fetch_begin) and asks each frame whether
// it's done (purr_fetch_poll), and the answer comes back on the frame's
// thread, as data. Nothing is timed but what a request asks to be: a server
// that never answers is a fetch that never ends, as a browser's fetch is, and
// a request with a time limit (SetTimeout) ends when that passes, by
// purr_time_now_ns, which never steps back. The limit is the one authority:
// the poll says the request timed out once it's past with the thread not
// done, and the thread, which looks at the same limit wherever it waits
// (connecting, the TLS handshake, sending, receiving), stops there and frees
// what it holds. A thread inside the system's name lookup, which nothing
// interrupts, stops as that returns.
//
// What's refused, with PURR_IO_FAILED: a body past PURR_FETCH_LIMIT (read no
// further, so a hostile server can't fill memory), headers past 64 KiB, more
// than 5 redirects, a status outside 200 to 299 (but 404, which is
// PURR_IO_NOT_FOUND), a certificate the system doesn't trust, and anything
// else that goes wrong.

#include "fetch.h"

#ifndef __wasm__

#include <stdlib.h>
#include <string.h>

#include "http.h"
#include "purr/page.h"
#include "purr/time.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#endif

enum { REDIRECTS = 5 };

typedef struct fetch {
    struct fetch *next;
    uint32_t ticket;
    char *url;
    // Web.Request's: a method, its headers' lines and a body to send, and an
    // answer of any status is the result. NULL for Web.Fetch's GET.
    char *method;
    char *headers;
    uint8_t *send;
    size_t send_size;
    int status;     // The answer's, for a request
    uint64_t began, ended; // By purr_time_now_ns
    uint64_t deadline; // When a request's time limit passes, by purr_time_now_ns; 0 for none
    bool direct;    // Its answer is the first one's, wherever that redirects to
    bool done;      // The thread is finished with it
    bool forgotten; // Nobody will poll it: the thread frees it when it's done
    purr_io_error error;
    uint8_t *body;
    size_t size, room;
} fetch;

static struct {
    fetch *list;
    uint32_t next_ticket;
} fetches;

#ifdef _WIN32
static SRWLOCK fetch_lock = SRWLOCK_INIT;
static void lock(void) { AcquireSRWLockExclusive(&fetch_lock); }
static void unlock(void) { ReleaseSRWLockExclusive(&fetch_lock); }
#else
static pthread_mutex_t fetch_lock = PTHREAD_MUTEX_INITIALIZER;
static void lock(void) { pthread_mutex_lock(&fetch_lock); }
static void unlock(void) { pthread_mutex_unlock(&fetch_lock); }
#endif

static void free_fetch(fetch *f)
{
    free(f->body);
    free(f->url);
    free(f->method);
    free(f->headers);
    free(f->send);
    free(f);
}

// Whether a time limit there is has passed.
static bool late(const fetch *f)
{
    return f->deadline && purr_time_now_ns() >= f->deadline;
}

// Whether the thread has nothing left to work for: nobody will poll the request, or its time limit passed.
static bool unwanted(void *user)
{
    const fetch *f = user;
    lock();
    const bool gone = f->forgotten;
    unlock();
    return gone || late(f);
}

// The answer's head: Web.Fetch wants the file, a request any answer.
static bool begins(void *user, const purr_http_head *head)
{
    fetch *f = user;
    f->status = head->status;
    if (!f->method && head->status > 299) return false;
    if (head->has_length) {
        if (head->length > PURR_FETCH_LIMIT) return false;
        f->room = head->length ? (size_t)head->length : 1u;
        f->body = purr_alloc(f->room);
    }
    return true;
}

static bool takes(void *user, const uint8_t *data, const size_t size)
{
    fetch *f = user;
    if (size > PURR_FETCH_LIMIT - f->size) return false;
    if (size > f->room - f->size) {
        size_t room = f->room ? f->room * 2u : 65536u;
        while (room - f->size < size) room *= 2u;
        f->body = purr_realloc(f->body, f->room, room);
        f->room = room;
    }
    memcpy(f->body + f->size, data, size);
    f->size += size;
    return true;
}

// The whole fetch: requests, through redirects, to the body.
static purr_io_error get(fetch *f)
{
    purr_http ask = {.method = f->method, .url = f->url, .headers = f->headers, .body = f->send, .body_size = f->send_size,
                     .redirects = f->direct ? 0 : REDIRECTS, .stop = unwanted, .head = begins, .take = takes, .user = f};
    if (purr_http_ask(&ask) == PURR_HTTP_DONE) return PURR_IO_NONE;
    free(f->body);
    f->body = NULL;
    f->size = 0;
    if (late(f)) return PURR_IO_TIMED_OUT; // What it stopped for
    return !f->method && f->status == 404 ? PURR_IO_NOT_FOUND : PURR_IO_FAILED;
}

#ifdef _WIN32
static DWORD WINAPI fetch_thread(void *arg)
#else
static void *fetch_thread(void *arg)
#endif
{
    fetch *f = arg;
    const purr_io_error error = get(f);
    lock();
    f->error = error;
    f->ended = purr_time_now_ns();
    f->done = true;
    const bool gone = f->forgotten;
    if (gone) {
        fetch **at = &fetches.list;
        while (*at != f) at = &(*at)->next;
        *at = f->next;
    }
    unlock();
    if (gone) free_fetch(f);
    return 0;
}

static char *copy_text(const char *text)
{
    char *copy = purr_alloc(strlen(text) + 1);
    strcpy(copy, text);
    return copy;
}

static uint32_t start(fetch *f);

uint32_t purr_fetch_begin(const char *url)
{
    fetch *f = purr_alloc_zeroed(1, sizeof *f);
    f->url = copy_text(url);
    return start(f);
}

static fetch *request_of(const char *method, const char *url, const char *headers, const uint8_t *body, const uint32_t size,
                         const float timeout)
{
    fetch *f = purr_alloc_zeroed(1, sizeof *f);
    if (timeout > 0.0f) {
        const float seconds = timeout > PURR_REQUEST_TIMEOUT_MOST ? PURR_REQUEST_TIMEOUT_MOST : timeout;
        f->deadline = purr_time_now_ns() + (uint64_t)((double)seconds * 1e9);
        if (!f->deadline) f->deadline = 1; // 0 is no limit
    }
    f->url = copy_text(url);
    f->method = copy_text(method);
    f->headers = copy_text(headers);
    if (size) {
        f->send = purr_alloc(size);
        memcpy(f->send, body, size);
        f->send_size = size;
    }
    return f;
}

uint32_t purr_request_begin(const char *method, const char *url, const char *headers, const uint8_t *body, const uint32_t size,
                            const float timeout)
{
    return start(request_of(method, url, headers, body, size, timeout));
}

uint32_t purr_request_direct_begin(const char *url, const char *headers, const float timeout)
{
    fetch *f = request_of("GET", url, headers, NULL, 0, timeout);
    f->direct = true;
    return start(f);
}

// Gives `f` a ticket and a thread of its own.
static uint32_t start(fetch *f)
{
    lock();
    do { fetches.next_ticket++; }
    while (!fetches.next_ticket || fetches.next_ticket == PURR_FETCH_INVALID_URL || fetches.next_ticket == PURR_REQUEST_INVALID);
    f->ticket = fetches.next_ticket;
    f->began = f->ended = purr_time_now_ns();
    f->next = fetches.list;
    fetches.list = f;
    unlock();
#ifdef _WIN32
    HANDLE thread = CreateThread(NULL, 0, fetch_thread, f, 0, NULL);
    const bool started = thread != NULL;
    if (thread) CloseHandle(thread);
#else
    pthread_t thread;
    const bool started = pthread_create(&thread, NULL, fetch_thread, f) == 0;
    if (started) pthread_detach(thread);
#endif
    if (!started) { // No thread to fetch on: it's done, having failed
        lock();
        f->done = true;
        f->error = PURR_IO_FAILED;
        unlock();
    }
    return f->ticket;
}

bool purr_fetch_poll(const uint32_t ticket, purr_io_error *error, uint8_t **data, uint32_t *size)
{
    int32_t status;
    return purr_request_poll(ticket, error, &status, data, size);
}

double purr_request_took(const uint32_t ticket)
{
    double took = 0.0;
    lock();
    for (const fetch *f = fetches.list; f; f = f->next) {
        if (f->ticket == ticket) took = (double)(f->ended - f->began) * 1e-9;
    }
    unlock();
    return took;
}

bool purr_request_poll(const uint32_t ticket, purr_io_error *error, int32_t *status, uint8_t **data, uint32_t *size)
{
    *status = 0;
    lock();
    fetch **at = &fetches.list;
    while (*at && (*at)->ticket != ticket) at = &(*at)->next;
    fetch *f = *at;
    if (!f) {
        unlock();
        *error = PURR_IO_FAILED;
        *data = NULL;
        *size = 0;
        return true;
    }
    if (!f->done && late(f)) {
        // Its time is up, and this is where that's said. The thread stops where it next looks, and frees it
        f->forgotten = true;
        unlock();
        *error = PURR_IO_TIMED_OUT;
        *data = NULL;
        *size = 0;
        return true;
    }
    if (!f->done) {
        unlock();
        return false;
    }
    *at = f->next;
    unlock();
    *error = f->error;
    *status = f->status;
    *data = f->body;
    *size = (uint32_t)f->size;
    if (f->size > PURR_FETCH_LIMIT) { // Never, but the limit is the wrapper's promise
        free(f->body);
        *error = PURR_IO_FAILED;
        *data = NULL;
        *size = 0;
    }
    f->body = NULL; // The caller's now
    free_fetch(f);
    return true;
}

void purr_fetch_forget(const uint32_t ticket)
{
    lock();
    fetch **at = &fetches.list;
    while (*at && (*at)->ticket != ticket) at = &(*at)->next;
    fetch *f = *at;
    // Whether its thread is gone, as the lock says: once it's let go, a thread still running can finish and free `f`
    const bool done = f && f->done;
    if (done) *at = f->next;         // Its thread is gone: free it here
    else if (f) f->forgotten = true; // Its thread frees it, and stops when it looks
    unlock();
    if (done) free_fetch(f);
}

#endif
