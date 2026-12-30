#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE // pthread_getattr_np
#elif defined(_WIN32) && (!defined(_WIN32_WINNT) || _WIN32_WINNT < 0x0602)
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0602 // GetCurrentThreadStackLimits
#endif

#include "purr/endless.h"

#include <stdio.h>

#include "purr/debug.h"
#include "purr/page.h"
#include "purr/time.h"
#include "purr/worker.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif !defined(__wasm__)
#include <pthread.h>
#endif

// See purr/endless.h.

#define MEMORY_NS 20000000u // How often the program's memory is looked at, which takes the system a moment
#define STACK_LEFT (128u * 1024u) // What saying it takes, and what the functions it's left through do on their way out

uint32_t purr_endless_rounds_now = PURR_ENDLESS_ROUNDS;
uint64_t purr_endless_after_ns = (uint64_t)PURR_ENDLESS_SECONDS * 1000000000u;
uint64_t purr_endless_after_bytes = PURR_ENDLESS_MEMORY;

static uint32_t frames; // One more each time a session asks why (purr_endless_why)

static bool left_something(void)
{
    return purr_endless_rounds() != PURR_ENDLESS_ROUNDS;
}

// Said once, by the first of the threads that come to it
static void leave(const char *text, const char *file, const int line)
{
    if (__atomic_exchange_n(&purr_endless_rounds_now, 1u, __ATOMIC_ACQ_REL) != 1u) purr_debug_error(text, file, line);
}

// Whether the program took too much memory since this thread first asked in this frame: what the loop or function adds to,
// or spawns, would use up the computer's long before its time is over
static bool took_too_much(const uint64_t now)
{
    static PURR_THREAD_LOCAL struct {
        uint64_t had, at;
        uint32_t frame;
        bool any;
    } before;
    const uint32_t frame = __atomic_load_n(&frames, __ATOMIC_RELAXED);
    const bool first = !before.any || before.frame != frame;
    if (!first && now - before.at < MEMORY_NS) return false;
    before.at = now;
    const uint64_t has = purr_memory_program();
    if (first) {
        before.any = true;
        before.frame = frame;
        before.had = has;
    }
    return before.had && has > before.had && has - before.had > purr_endless_after_bytes;
}

uint32_t purr_endless_round(uint64_t *since, const char *file, const int line)
{
    if (purr_worker_current()) return PURR_ENDLESS_ROUNDS;
    if (left_something()) return 0;
    const uint64_t now = purr_time_now_ns();
    if (!*since) *since = now;
    if (took_too_much(now)) {
        leave("purr: this loop goes on and on, and what it makes took 2 GB of memory, so the match was stopped. Change something in it "
              "that ends it: what its condition reads, or a break.", file, line);
        return 0;
    }
    if (now - *since < purr_endless_after_ns) return PURR_ENDLESS_ROUNDS;
    leave("purr: this loop went round for 10 seconds without coming to an end, so the match was stopped. Change something in it that "
          "ends it: what its condition reads, or a break. If it only has a lot to do, spread it over several ticks.", file, line);
    return 0;
}

uint32_t purr_endless_commands(uint64_t *since)
{
    if (left_something()) return 0;
    const uint64_t now = purr_time_now_ns();
    if (!*since) *since = now;
    return took_too_much(now) || now - *since >= purr_endless_after_ns ? 0 : PURR_ENDLESS_ROUNDS;
}

void purr_endless_chain_left(const char *what, const uint32_t depth, const char *when)
{
    char text[400];
    snprintf(text, sizeof text, "purr: an endless chain of events: %s is %u deep in one %s, so the match was stopped. Look for a handler "
                                "that spawns or sends what sets it off again, by itself or through others, and give it a case in which it "
                                "doesn't.", what, (unsigned)depth, when);
    leave(text, NULL, 0);
}

// The least address the calls on this thread may come to, 0 where that can't be told
static uintptr_t stack_end(void)
{
    uintptr_t low = 0, size = 0;
#if defined(_WIN32)
    ULONG_PTR from, to;
    GetCurrentThreadStackLimits(&from, &to);
    low = (uintptr_t)from;
    size = (uintptr_t)(to - from);
#elif defined(__APPLE__)
    size = pthread_get_stacksize_np(pthread_self());
    low = (uintptr_t)pthread_get_stackaddr_np(pthread_self()) - size;
#elif defined(__linux__)
    pthread_attr_t of;
    if (pthread_getattr_np(pthread_self(), &of) == 0) {
        void *at = NULL;
        size_t many = 0;
        if (pthread_attr_getstack(&of, &at, &many) == 0) {
            low = (uintptr_t)at;
            size = many;
        }
        pthread_attr_destroy(&of);
    }
#endif
    return low ? low + (size / 4u < STACK_LEFT ? size / 4u : STACK_LEFT) : 0;
}

// This thread's calls since the last frame, as a loop's rounds
static PURR_THREAD_LOCAL struct {
    uintptr_t end; // 1 where it can't be told
    uint64_t since;
    uint32_t frame, left;
} calls;

bool purr_endless_call(const char *file, const int line)
{
    const char here = 0;
#if defined(_WIN32)
    calls.end = stack_end(); // Costs nothing there, and a thread may run on another stack (a fiber's)
#else
    if (!calls.end) {
        const uintptr_t end = stack_end();
        calls.end = end ? end : 1u;
    }
#endif
    if ((uintptr_t)&here < calls.end) {
        leave("purr: this function calls itself, by itself or through others, until there's no room left for another call, so the match "
              "was stopped. Give it a case in which it returns without calling itself.", file, line);
        return true;
    }
    const uint32_t frame = __atomic_load_n(&frames, __ATOMIC_RELAXED);
    if (calls.frame != frame || !calls.left) {
        calls.frame = frame;
        calls.left = PURR_ENDLESS_ROUNDS;
        calls.since = 0;
    }
    if (left_something()) return !purr_worker_current();
    if (--calls.left) return false;
    calls.left = PURR_ENDLESS_ROUNDS;
    if (purr_worker_current()) return false;
    const uint64_t now = purr_time_now_ns();
    if (!calls.since) calls.since = now;
    if (took_too_much(now)) {
        leave("purr: this function goes on calling itself, by itself or through others, and what it makes took 2 GB of memory, so the "
              "match was stopped. Give it a case in which it returns without calling itself.", file, line);
        return true;
    }
    if (now - calls.since < purr_endless_after_ns) return false;
    leave("purr: this function went on calling itself, by itself or through others, for 10 seconds, so the match was stopped. Give it a "
          "case in which it returns without calling itself.", file, line);
    return true;
}

const char *purr_endless_why(const bool forget)
{
    __atomic_add_fetch(&frames, 1u, __ATOMIC_RELAXED);
    if (!left_something()) return NULL;
    if (forget) __atomic_store_n(&purr_endless_rounds_now, PURR_ENDLESS_ROUNDS, __ATOMIC_RELAXED);
    return "The match was stopped, as its code has a loop, a function or a chain of events that never ends. The error in the log says which.";
}
