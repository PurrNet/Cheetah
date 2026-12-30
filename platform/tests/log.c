// A program with a log (purr_platform_log_begin, platform/src/log.c), which
// log.mjs runs: it says something on stderr, then ends as it's asked.
//
//   purr_platform_log <folder> end|crash|abort|out|threads
//
// `end` returns from main, `crash` writes through a null pointer, `abort`
// calls abort(), as the engine's stops do, and `out` stops as running out of
// memory does (purr_memory_ran_out), without running out. `threads` prints from
// one thread what another logs beside. Built with AddressSanitizer it
// says so first: the sanitizer catches a crash before the log can.

#include "purr/debug.h"
#include "purr/page.h"
#include "purr/platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#endif

#define BESIDE 2000 // Lines of each thread (log.mjs counts them)

#if defined(_WIN32)
static DWORD WINAPI print_lines(void *unused)
#else
static void *print_lines(void *unused)
#endif
{
    (void)unused;
    for (int i = 0; i < BESIDE; i++) fprintf(stderr, "printed beside: %d\n", i);
    return 0;
}

static void log_beside_prints(void)
{
#if defined(_WIN32)
    const HANDLE printing = CreateThread(NULL, 0, print_lines, NULL, 0, NULL);
    if (!printing) abort();
#else
    pthread_t printing;
    if (pthread_create(&printing, NULL, print_lines, NULL) != 0) abort();
#endif
    for (int i = 0; i < BESIDE; i++) purr_debug_print("logged beside: %d\n", i);
#if defined(_WIN32)
    WaitForSingleObject(printing, INFINITE);
    CloseHandle(printing);
#else
    pthread_join(printing, NULL);
#endif
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: purr_platform_log <folder> end|crash|abort|out|threads\n");
        return 2;
    }
    purr_platform_log_begin("dev.purrnet.logtest", argv[1]);
    const char *path = purr_platform_log_path();
#if __has_feature(address_sanitizer)
    printf("sanitized\n"); // AddressSanitizer catches a crash first, and ends the program itself
#endif
    printf("log %s\n", path ? path : "(none)");
    fflush(stdout);
    purr_debug_log("logged by a game");
    fprintf(stderr, "said before the end: %s\n", argv[2]);
    if (strcmp(argv[2], "crash") == 0) {
        volatile int *volatile nowhere = NULL;
        *nowhere = 1;
    }
    if (strcmp(argv[2], "threads") == 0) log_beside_prints();
    if (strcmp(argv[2], "abort") == 0) abort();
    if (strcmp(argv[2], "out") == 0) purr_memory_ran_out("a test's 12 bytes", 1500);
    return 0;
}
