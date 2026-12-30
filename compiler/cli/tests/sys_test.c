// Paths made whole (path_absolute): a file that isn't there yet, as the one a
// run with no window is given to write, is where it was typed from this
// folder, under the path it has once it's written.

#ifndef _WIN32
#define _DEFAULT_SOURCE // symlink, utimensat under strict C
#endif

#include <ctype.h>
#include <stdio.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "folders.h"
#include "sys.h"
#include "line.h"
#include "old_time.h"
#include "purr_test.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#define test_dup _dup
#define test_dup2 _dup2
#define test_fileno _fileno
#define test_close _close
#else
#include <poll.h>
#include <unistd.h>
#define test_dup dup
#define test_dup2 dup2
#define test_fileno fileno
#define test_close close
#endif

#define WORK "sys_test_out"

PURR_TEST(sys_file_stamp_sees_other_bytes_with_the_old_time)
{
    sys_mkdirs(WORK);
    const char *path = WORK "/old-time.txt";
    PURR_REQUIRE(sys_write_text(path, "speed: 3"));
    const uint64_t before = sys_file_stamp(path), written = sys_file_written(path);
    PURR_CHECK(before != 0);
    PURR_CHECK(sys_file_stamp(path) == before);
    char *text = sys_read_file(path, NULL); // Reading it changes nothing
    free(text);
    PURR_CHECK(sys_file_stamp(path) == before);
    sys_sleep_ms(20);
    PURR_REQUIRE(written_with_old_time(path, "speed: 7", 8));
    PURR_CHECK(sys_file_written(path) == written);
    PURR_CHECK(sys_file_stamp(path) != before);
    PURR_CHECK(sys_file_stamp(WORK "/none.txt") == 0);
    sys_remove(path);
}

#ifdef _WIN32
static DWORD WINAPI let_go_soon(void *holding)
{
    Sleep(300);
    CloseHandle(holding);
    return 0;
}

// The game's library as it was just linked, which an antivirus reads first
PURR_TEST(sys_library_open_waits_for_one_another_program_has_open)
{
    char system[MAX_PATH], from[MAX_PATH + 16];
    PURR_REQUIRE(GetSystemDirectoryA(system, sizeof system) != 0);
    snprintf(from, sizeof from, "%s\\version.dll", system);
    sys_mkdirs(WORK);
    const char *path = WORK "/held.dll";
    PURR_REQUIRE(CopyFileA(from, path, FALSE));
    HANDLE holding = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    PURR_REQUIRE(holding != INVALID_HANDLE_VALUE);
    HANDLE letting_go = CreateThread(NULL, 0, let_go_soon, holding, 0, NULL);
    PURR_REQUIRE(letting_go != NULL);
    void *library = sys_library_open(path);
    PURR_CHECK(library != NULL);
    WaitForSingleObject(letting_go, INFINITE);
    CloseHandle(letting_go);
    sys_library_close(library);
    PURR_CHECK(sys_library_open(WORK "/no-such.dll") == NULL);
    sys_remove(path);
}
#endif

PURR_TEST(cli_progress_overwrites_without_blank_frames)
{
    FILE *capture = tmpfile();
    PURR_REQUIRE(capture != NULL);
    fflush(stdout);
    const int saved = test_dup(test_fileno(stdout));
    PURR_REQUIRE(saved >= 0);
    PURR_REQUIRE(test_dup2(test_fileno(capture), test_fileno(stdout)) >= 0);
    line_draw_pair("Compiling C/C++: long_filename.c", "[====>] 50% 1/2");
    line_draw_pair("Linking", "[==>]");
    const long frames = ftell(capture);
    line_clear();
    test_dup2(saved, test_fileno(stdout));
    test_close(saved);
    rewind(capture);
    char output[512] = {0};
    const size_t n = fread(output, 1, sizeof output - 1, capture);
    fclose(capture);
    PURR_CHECK(frames > 0 && (size_t)frames < n);
    // Full-row erasure is allowed at completion, never between frames.
    const char *erase = strstr(output, "\x1b[2K");
    PURR_CHECK(erase != NULL && erase >= output + frames);
    PURR_CHECK(strstr(output, "long_filename.c") != NULL);
    PURR_CHECK(strstr(output, "Linking\x1b[K") != NULL);
    PURR_CHECK(strstr(output, "[==>]\x1b[K") != NULL);
}

PURR_TEST(cli_terminal_lines_preserve_boundaries_and_final_partial_line)
{
    FILE *input = tmpfile();
    PURR_REQUIRE(input != NULL);
    char long_line[301];
    memset(long_line, 'a', sizeof long_line - 1);
    long_line[sizeof long_line - 1] = '\0';
    fprintf(input, "r\r\n\n%s\ntail", long_line);
    rewind(input);
    const int saved = test_dup(test_fileno(stdin));
    PURR_REQUIRE(saved >= 0);
    PURR_REQUIRE(test_dup2(test_fileno(input), test_fileno(stdin)) >= 0);
    clearerr(stdin);
    sys_read_lines();
    char first[256], rest[46];
    memset(first, 'a', sizeof first - 1);
    first[sizeof first - 1] = '\0';
    memset(rest, 'a', sizeof rest - 1);
    rest[sizeof rest - 1] = '\0';
    const char *expected[] = {"r", "", first, rest, "tail"};
    size_t count = 0;
    const int64_t deadline = sys_now_ms() + 5000;
    while (count < sizeof expected / sizeof expected[0] && sys_now_ms() < deadline) {
        char line[256];
        if (sys_typed_line(line, sizeof line)) {
            PURR_CHECK(count < sizeof expected / sizeof expected[0]);
            if (count < sizeof expected / sizeof expected[0]) PURR_CHECK(strcmp(line, expected[count]) == 0);
            count++;
        } else sys_sleep_ms(1);
    }
    PURR_CHECK(count == sizeof expected / sizeof expected[0]);
    test_dup2(saved, test_fileno(stdin));
    test_close(saved);
    clearerr(stdin);
    fclose(input);
}

typedef struct activity_probe {
    atomic_int draws;
    int ended;
} activity_probe;

static void probe_activity(void *user, const bool done)
{
    activity_probe *probe = user;
    if (done) probe->ended++;
    else atomic_fetch_add_explicit(&probe->draws, 1, memory_order_relaxed);
}

PURR_TEST(cli_activity_animates_and_preserves_diagnostics)
{
    FILE *capture = tmpfile();
    PURR_REQUIRE(capture != NULL);
    fflush(stderr);
    const int saved = test_dup(test_fileno(stderr));
    PURR_REQUIRE(saved >= 0);
    PURR_REQUIRE(test_dup2(test_fileno(capture), test_fileno(stderr)) >= 0);
#ifdef _WIN32
    SetStdHandle(STD_ERROR_HANDLE, (HANDLE)_get_osfhandle(test_fileno(stderr)));
#endif
    bool started = true, animated = true, deferred = true;
    bool native_stderr = true;
    activity_probe probe = {0};
    atomic_init(&probe.draws, 0);
    // Repeat to catch a stale descriptor/thread carrying over into the next build.
    for (int round = 0; round < 2; round++) {
        const long captured_before = ftell(capture);
        sys_activity *activity = sys_activity_begin(probe_activity, &probe);
        if (!activity) { started = false; break; }
        // More than the replay buffer, plus ANSI text and newlines.
        for (int i = 0; i < 9000; i++) fputc('a', stderr);
        fputs("\n\x1b[33mwarning\x1b[0m\n", stderr);
        fflush(stderr);
        deferred &= ftell(capture) == captured_before;
        const int before = atomic_load_explicit(&probe.draws, memory_order_relaxed);
        sys_sleep_ms(240);
        sys_activity_end(activity);
#ifdef _WIN32
        native_stderr &= GetStdHandle(STD_ERROR_HANDLE) == (HANDLE)_get_osfhandle(test_fileno(stderr));
        DWORD flags = 0;
        native_stderr &= GetHandleInformation(GetStdHandle(STD_ERROR_HANDLE), &flags) != 0
            && (flags & HANDLE_FLAG_INHERIT) != 0;
        const char *const child[] = {"cmd.exe", "/d", "/c", "echo child>&2", NULL};
#else
        const char *const child[] = {"/bin/sh", "-c", "printf 'child\\n' >&2", NULL};
#endif
        native_stderr &= sys_run(child, NULL, false) == 0;
        animated &= atomic_load_explicit(&probe.draws, memory_order_relaxed) > before;
    }
    fputs("restored\n", stderr);
    fflush(stderr);
    test_dup2(saved, test_fileno(stderr));
#ifdef _WIN32
    SetStdHandle(STD_ERROR_HANDLE, (HANDLE)_get_osfhandle(test_fileno(stderr)));
#endif
    test_close(saved);
    rewind(capture);
    bool exact = true;
    for (int round = 0; round < 2; round++) {
        for (int i = 0; i < 9000; i++) exact &= fgetc(capture) == 'a';
        const char *tail = "\n\x1b[33mwarning\x1b[0m\n";
        for (; *tail; tail++) exact &= fgetc(capture) == (unsigned char)*tail;
#ifdef _WIN32
        const char *child_text = "child\r\n";
#else
        const char *child_text = "child\n";
#endif
        for (; *child_text; child_text++) exact &= fgetc(capture) == (unsigned char)*child_text;
    }
    const char *restored = "restored\n";
    for (; *restored; restored++) exact &= fgetc(capture) == (unsigned char)*restored;
    exact &= fgetc(capture) == EOF;
    fclose(capture);
    PURR_CHECK(started);
    PURR_CHECK(animated);
    PURR_CHECK(deferred);
    PURR_CHECK(probe.ended == 2);
    PURR_CHECK(exact);
    PURR_CHECK(native_stderr);
}

// From the root, and with forward slashes alone: the same file from any folder.
static bool whole(const char *path)
{
    if (strchr(path, '\\')) return false;
#ifdef _WIN32
    return isalpha((unsigned char)path[0]) && path[1] == ':' && path[2] == '/';
#else
    return path[0] == '/';
#endif
}

// Whether `typed` made whole is `name` in `folder`, a path that's whole already.
static bool is_in(const char *typed, const char *folder, const char *name)
{
    char *got = path_absolute(typed);
    char *expected = path_join(folder, name);
    const bool same = strcmp(got, expected) == 0;
    if (!same) printf("    '%s' is '%s', not '%s'\n", typed, got, expected);
    free(expected);
    free(got);
    return same;
}

PURR_TEST(absolute_path_of_a_file_not_there_yet)
{
    sys_remove_tree(WORK);
    PURR_REQUIRE(sys_mkdirs(WORK "/shots"));
    char *here = path_absolute(".");
    char *work = path_absolute(WORK);
    char *shots = path_absolute(WORK "/shots");
    PURR_CHECK(whole(here));
    PURR_CHECK(is_in(WORK, here, WORK));
    PURR_CHECK(is_in(WORK "/shots", work, "shots"));

    // A file to be written, in a folder that's there: nothing is made of it
    char *frame = path_absolute(WORK "/shots/frame.png");
    PURR_CHECK(whole(frame));
    PURR_CHECK(is_in(WORK "/shots/frame.png", shots, "frame.png"));
    PURR_CHECK(!sys_exists(frame));
    // A name alone is in this folder
    PURR_CHECK(is_in("sys_test_not_there.png", here, "sys_test_not_there.png"));
    PURR_CHECK(!sys_exists("sys_test_not_there.png"));
    // Folders that aren't there either, which whoever writes the file may make
    PURR_CHECK(is_in(WORK "/not/there/frame.png", work, "not/there/frame.png"));
    PURR_CHECK(is_in(WORK "/not/", work, "not"));
    PURR_CHECK(!sys_exists(WORK "/not"));
    // The part that's there says where it is: up from a folder is the one it's in
    PURR_CHECK(is_in(WORK "/shots/../frame.png", work, "frame.png"));
    PURR_CHECK(is_in("./" WORK "/shots/./frame.png", shots, "frame.png"));
    // A whole path stays what it is
    char *elsewhere = path_join(work, "not/there/frame.png");
    PURR_CHECK(is_in(elsewhere, work, "not/there/frame.png"));
    free(elsewhere);
    // No path names nothing
    char *none = path_absolute("");
    PURR_CHECK(strcmp(none, "") == 0);
    free(none);

    // Written through the whole path, it's the file that was typed, and its path is the same once it's there
    PURR_CHECK(sys_write_text(frame, "a frame"));
    PURR_CHECK(sys_exists(WORK "/shots/frame.png"));
    PURR_CHECK(is_in(WORK "/shots/frame.png", shots, "frame.png"));

#ifndef _WIN32
    // Through a link, a file is in the folder the link names, there or not
    PURR_REQUIRE(symlink("shots", WORK "/link") == 0);
    PURR_CHECK(is_in(WORK "/link", work, "shots"));
    PURR_CHECK(is_in(WORK "/link/frame.png", shots, "frame.png"));
    PURR_CHECK(is_in(WORK "/link/later.png", shots, "later.png"));
    PURR_CHECK(is_in(WORK "/link/../later.png", work, "later.png"));
#endif

    free(frame);
    free(shots);
    free(work);
    free(here);
    sys_remove_tree(WORK);
}

// A run's folder is its own while it has the folder's lock (open_run in build.c)
PURR_TEST(a_locked_file_is_one_process_holders_at_a_time)
{
    sys_remove_tree(WORK);
    PURR_REQUIRE(sys_mkdirs(WORK));
    sys_lock *held = sys_lock_file(WORK "/watch-1.lock");
    PURR_REQUIRE(held != NULL);
    PURR_CHECK(sys_exists(WORK "/watch-1.lock"));
    // Another holder, even in this process, waits for it to be let go of
    sys_lock *again = sys_lock_file(WORK "/watch-1.lock");
    PURR_CHECK(again == NULL);
    // ...which leaves the others free
    sys_lock *beside = sys_lock_file(WORK "/watch-2.lock");
    PURR_CHECK(beside != NULL);
    sys_unlock(held);
    again = sys_lock_file(WORK "/watch-1.lock");
    PURR_CHECK(again != NULL);
    if (again) sys_unlock(again);
    if (beside) sys_unlock(beside);
    sys_remove_tree(WORK);
}

#ifdef _WIN32
static DWORD WINAPI let_go_later(void *held)
{
    Sleep(300);
    CloseHandle((HANDLE)held);
    return 0;
}
#endif

// The host Unity loads is written under one name by every build (build_embed_host), and on Windows a file another
// program has open isn't replaced: a hold that ends is waited for, one that doesn't is said
PURR_TEST(a_file_another_program_holds_for_a_moment_is_still_replaced)
{
    sys_remove_tree(WORK);
    PURR_REQUIRE(sys_mkdirs(WORK));
    PURR_REQUIRE(sys_write_text(WORK "/host.dll", "old"));
    PURR_REQUIRE(sys_write_text(WORK "/host.tmp", "new"));
#ifdef _WIN32
    // As a reader that shares reading alone has it: nothing replaces it meanwhile
    HANDLE held = CreateFileA(WORK "/host.dll", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    PURR_REQUIRE(held != INVALID_HANDLE_VALUE);
    PURR_CHECK(!sys_rename(WORK "/host.tmp", WORK "/host.dll"));
    int64_t from = sys_now_ms();
    PURR_CHECK(!sys_rename_held(WORK "/host.tmp", WORK "/host.dll", 100));
    PURR_CHECK(sys_now_ms() - from >= 100); // It waited as long as it was told before it gave up
    PURR_CHECK(sys_exists(WORK "/host.tmp"));
    HANDLE later = CreateThread(NULL, 0, let_go_later, held, 0, NULL);
    PURR_REQUIRE(later != NULL);
    from = sys_now_ms();
    PURR_CHECK(sys_rename_held(WORK "/host.tmp", WORK "/host.dll", 20000));
    PURR_CHECK(sys_now_ms() - from < 15000); // ...and no longer than the hold lasts
    WaitForSingleObject(later, INFINITE);
    CloseHandle(later);
    // What is no hold is said at once: nothing to rename
    from = sys_now_ms();
    PURR_CHECK(!sys_rename_held(WORK "/host.tmp", WORK "/host.dll", 20000));
    PURR_CHECK(sys_now_ms() - from < 15000);
#else
    PURR_CHECK(sys_rename_held(WORK "/host.tmp", WORK "/host.dll", 100));
    PURR_CHECK(!sys_rename_held(WORK "/host.tmp", WORK "/host.dll", 100));
#endif
    size_t size = 0;
    char *now = sys_read_file(WORK "/host.dll", &size);
    PURR_CHECK(now != NULL && size == 3 && memcmp(now, "new", 3) == 0);
    free(now);
    PURR_CHECK(!sys_exists(WORK "/host.tmp"));
    sys_remove_tree(WORK);
}

#ifdef _WIN32
// A file another program reads: one that shares reading alone, or has it in its memory, as a compiler does
typedef struct reader {
    HANDLE file, mapping;
    const void *bytes;
} reader;

static DWORD WINAPI reader_goes(void *of)
{
    reader *r = of;
    Sleep(300);
    if (r->bytes) UnmapViewOfFile(r->bytes);
    if (r->mapping) CloseHandle(r->mapping);
    CloseHandle(r->file);
    return 0;
}
#endif

#ifndef _WIN32
// A pipe another thread is making as a compiler starts, which popen's are on macOS: its reader hears its end when its
// own writer goes, not when the compiler does
PURR_TEST(a_program_started_keeps_no_file_of_ours_open)
{
    const char *const waits[] = {"cat", NULL}; // Until it's told to go
    for (int kept = 0; kept < 2; kept++) {
        int ends[2], held[2];
        PURR_REQUIRE(pipe(held) == 0); // What the program reads, open while this test is
        const int input = dup(0);
        dup2(held[0], 0);
        PURR_REQUIRE(pipe(ends) == 0);
        sys_process *p = kept ? sys_start_kept(waits) : sys_start(waits, NULL);
        PURR_REQUIRE(p != NULL);
        close(ends[1]);
        struct pollfd end = {.fd = ends[0], .events = POLLIN};
        char byte;
        PURR_CHECK(poll(&end, 1, 20000) == 1 && read(ends[0], &byte, 1) == 0);
        sys_kill(p);
        close(ends[0]);
        close(held[0]);
        close(held[1]);
        if (input >= 0) dup2(input, 0), close(input);
    }
}
#endif

// Every way purr and purrc write a file that was there: a reader that goes in a moment isn't the end of a build
PURR_TEST(a_file_another_program_holds_for_a_moment_is_still_written)
{
    enum { WRITTEN, COPIED, KEPT, CUT, REPLACED, WAYS };
    for (int way = 0; way < WAYS; way++) {
        sys_remove_tree(WORK);
        PURR_REQUIRE(sys_mkdirs(WORK));
        const char *at = WORK "/game.c", *text = way == CUT ? "one" : "the new";
        PURR_REQUIRE(sys_write_text(at, way == CUT ? "one and more" : "the old"));
        PURR_REQUIRE(sys_write_text(WORK "/fresh", text));
#ifdef _WIN32
        reader r = {CreateFileA(at, GENERIC_READ, FILE_SHARE_READ | (way == CUT ? FILE_SHARE_WRITE : 0u), NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL), NULL, NULL};
        PURR_REQUIRE(r.file != INVALID_HANDLE_VALUE);
        if (way == CUT) {
            r.mapping = CreateFileMappingA(r.file, NULL, PAGE_READONLY, 0, 0, NULL);
            r.bytes = r.mapping ? MapViewOfFile(r.mapping, FILE_MAP_READ, 0, 0, 0) : NULL;
            PURR_REQUIRE(r.bytes != NULL);
        }
        HANDLE goes = CreateThread(NULL, 0, reader_goes, &r, 0, NULL);
        PURR_REQUIRE(goes != NULL);
#endif
        const bool ok = way == WRITTEN ? sys_write_text(at, text) : way == COPIED ? sys_copy_file(WORK "/fresh", at)
                      : way == REPLACED ? folder_replace(WORK "/fresh", at) : folder_write_kept(at, text, strlen(text));
        PURR_CHECK(ok);
#ifdef _WIN32
        WaitForSingleObject(goes, INFINITE);
        CloseHandle(goes);
#endif
        char *now = sys_read_file(at, NULL);
        PURR_CHECK(now != NULL && strcmp(now, text) == 0);
        free(now);
    }
    sys_remove_tree(WORK);
}

