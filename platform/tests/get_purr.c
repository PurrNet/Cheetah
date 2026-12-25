// One fetch of an engine's own purr (platform/editor/get_purr.h), as get_purr.mjs asks for it:
//
//   purr_get_tests <release.json> [options]     fetches to its end and prints what came of it
//     --stop-at <bytes>    stops it there, and prints that
//     --begin-again        ...and begins it again at once
//     --lock-from <byte>   the disk has no room from that byte of the .part file on
//     --time               prints how long it took
//
// PURR_RELEASES and PURR_TOOLCHAINS say from where and to where, as for a plugin.

#if !defined(_WIN32) && !defined(__APPLE__)
#define _GNU_SOURCE
#endif

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static void rest(const unsigned ms) { Sleep(ms); }
#else
#include <sys/resource.h>
#include <time.h>
static void rest(const unsigned ms)
{
    const struct timespec t = {(time_t)(ms / 1000u), (long)(ms % 1000u) * 1000000L};
    nanosleep(&t, NULL);
}
#endif

#include "get_purr.h"
#include "purr/time.h"

// A disk with no room past a byte of a file. On Windows another handle holds the rest of it locked, and a write there
// fails as it does on a full disk; elsewhere no file of this program may grow past it.
static bool fill(const purr_get *g, const long long from)
{
#ifdef _WIN32
    char part[4200];
    wchar_t wide[4200];
    snprintf(part, sizeof part, "%s.part", purr_get_folder(g));
    MultiByteToWideChar(CP_UTF8, 0, part, -1, wide, 4200);
    const HANDLE f = CreateFileW(wide, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                                 OPEN_ALWAYS, 0, NULL);
    return f != INVALID_HANDLE_VALUE && LockFile(f, (DWORD)from, 0, 1u << 30, 0);
#else
    (void)g;
    signal(SIGXFSZ, SIG_IGN);
    const struct rlimit most = {(rlim_t)from, (rlim_t)from};
    return setrlimit(RLIMIT_FSIZE, &most) == 0;
#endif
}

int main(const int argc, char **argv)
{
    if (argc < 2) return 2;
    long long stop_at = -1, lock_from = -1;
    bool begin_again = false, timed = false;
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--begin-again") == 0) begin_again = true;
        else if (strcmp(argv[i], "--time") == 0) timed = true;
        else if (i + 1 < argc && strcmp(argv[i], "--stop-at") == 0) stop_at = atoll(argv[++i]);
        else if (i + 1 < argc && strcmp(argv[i], "--lock-from") == 0) lock_from = atoll(argv[++i]);
        else return 2;
    }
    static char text[65536];
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 2;
    text[fread(text, 1, sizeof text - 1, f)] = 0;
    fclose(f);
    purr_get *g = purr_get_new(&(purr_get_release){.engine = "godot", .text = text, .version = "0.0.1", .wait_ms = 60});
    if (lock_from >= 0 && !fill(g, lock_from)) {
        printf("the test can't fill the disk\n");
        return 2;
    }
    static purr_get_state s;
    const uint64_t began = purr_time_now_ns();
    purr_get_begin(g);
    for (;;) {
        purr_get_read(g, &s);
        if (s.phase != PURR_GET_FETCHING) break;
        if (stop_at >= 0 && s.got >= (uint64_t)stop_at) {
            purr_get_stop(g);
            stop_at = -1;
            if (begin_again) purr_get_begin(g);
        }
        rest(1);
    }
    static const char *const names[] = {"none", "missing", "idle", "fetching", "ready", "failed"};
    const double took = (double)(purr_time_now_ns() - began) / 1e6;
    printf("%s\n%llu\n%s\n%s\n%s\n", names[s.phase], (unsigned long long)s.got, purr_get_command(g), purr_get_url(g), s.words);
    if (timed) printf("%.0f ms\n", took);
    purr_get_free(g);
    return 0;
}
