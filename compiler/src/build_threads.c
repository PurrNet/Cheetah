#if !defined(_WIN32) && !defined(__APPLE__)
#define _DEFAULT_SOURCE
#endif
#include "build_threads.h"

#include "common.h"

#include <stdatomic.h>
#include <stddef.h>
#include <stdlib.h>

// purrc in a browser (the docs' playground, WASI) has no thread-spawn import, so there the caller's thread does
// every item, as it does wherever no other thread starts
#if defined(__wasi__)
#define ONE_THREAD 1
#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#include <unistd.h>
#endif

typedef struct each {
    uint32_t count;
    void (*work)(void *context, uint32_t i);
    void *context;
    atomic_uint next;
} each;

static void take(each *e)
{
    for (uint32_t i; (i = atomic_fetch_add(&e->next, 1u)) < e->count;) e->work(e->context, i);
}

#if defined(ONE_THREAD)
void build_threads_each(const uint32_t count, const uint32_t most, void (*work)(void *context, uint32_t i), void *context)
{
    (void)most;
    if (!count) return;
    each e = {.count = count, .work = work, .context = context};
    atomic_init(&e.next, 0u);
    take(&e);
}

void build_threads_release_arena(void)
{
    arena_reset();
}
#else
#ifdef _WIN32
static DWORD WINAPI thread_main(LPVOID e)
{
    arena_thread();
    take(e);
    return 0;
}
#else
static void *thread_main(void *e)
{
    arena_thread();
    take(e);
    return NULL;
}
#endif

enum { THREADS_MOST = 64 };

#ifndef _WIN32
// A thread with as much stack as the program's own: codegen goes as deep on one, and what a thread gets unasked is
// half a megabyte on macOS and less on some Linuxes. (Windows' have what the program's file says: purr_deep_stack.)
static bool start_thread(pthread_t *thread, void *(*main)(void *), void *context)
{
    pthread_attr_t with;
    if (pthread_attr_init(&with) != 0) return false;
    const bool started = pthread_attr_setstacksize(&with, 10u << 20) == 0 && pthread_create(thread, &with, main, context) == 0;
    pthread_attr_destroy(&with);
    return started;
}
#endif

static uint32_t processors(void)
{
#ifdef _WIN32
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    const long got = (long)info.dwNumberOfProcessors;
#else
    const long got = sysconf(_SC_NPROCESSORS_ONLN);
#endif
    return got < 1 ? 1u : got > THREADS_MOST ? THREADS_MOST : (uint32_t)got;
}

void build_threads_each(const uint32_t count, const uint32_t most, void (*work)(void *context, uint32_t i), void *context)
{
    if (!count) return;
    each e = {.count = count, .work = work, .context = context};
    atomic_init(&e.next, 0u);
    uint32_t threads = processors();
    if (most && threads > most) threads = most;
    if (threads > count) threads = count;
#ifdef _WIN32
    HANDLE handles[THREADS_MOST];
#else
    pthread_t handles[THREADS_MOST];
#endif
    uint32_t started = 0;
    for (uint32_t i = 1; i < threads; i++) { // The caller's thread is the first: one that can't start leaves fewer
#ifdef _WIN32
        handles[started] = CreateThread(NULL, 0, thread_main, &e, 0, NULL);
        if (!handles[started]) break;
#else
        if (!start_thread(&handles[started], thread_main, &e)) break;
#endif
        started++;
    }
    take(&e);
    for (uint32_t i = 0; i < started; i++) {
#ifdef _WIN32
        WaitForSingleObject(handles[i], INFINITE);
        CloseHandle(handles[i]);
#else
        pthread_join(handles[i], NULL);
#endif
    }
}

static bool releasing;
#ifdef _WIN32
static HANDLE releaser;

static DWORD WINAPI release_main(LPVOID blocks)
{
    arena_free_taken(blocks);
    return 0;
}
#else
static pthread_t releaser;

static void *release_main(void *blocks)
{
    arena_free_taken(blocks);
    return NULL;
}
#endif

static void release_wait(void)
{
    if (!releasing) return;
    releasing = false;
#ifdef _WIN32
    WaitForSingleObject(releaser, INFINITE);
    CloseHandle(releaser);
#else
    pthread_join(releaser, NULL);
#endif
}

void build_threads_release_arena(void)
{
    static bool at_exit;
    release_wait();
    // (A thread the program's end stopped halfway through free would leave the heap's lock taken)
    if (!at_exit) at_exit = atexit(release_wait) == 0;
    void *blocks = arena_take();
    if (!blocks) return;
#ifdef _WIN32
    releaser = at_exit ? CreateThread(NULL, 0, release_main, blocks, 0, NULL) : NULL;
    releasing = releaser != NULL;
#else
    releasing = at_exit && pthread_create(&releaser, NULL, release_main, blocks) == 0;
#endif
    if (!releasing) arena_free_taken(blocks);
}
#endif
