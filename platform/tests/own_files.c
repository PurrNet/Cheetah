// A file open as the program this one is inside of starts another (platform/src/own_file.h), and a library another
// program has open as it's loaded (purr/embed_load.h, purr/internal/held_file.h): on Windows either would keep the
// game's library from being loaded or replaced. Elsewhere an open file is in nobody's way, and there is nothing to hold.

#include <stdio.h>
#include <string.h>

#include "own_file.h" // platform/src
#include "purr/embed_load.h"
#include "purr_test.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <wchar.h>
#include <windows.h>

// `path` written with `mode`, a program started meanwhile that gets each handle that may be inherited and runs until
// `done`, and the file removed once this program is through with it: false where the other one keeps it
static bool let_go_of(const char *path, const char *mode, const HANDLE done, PROCESS_INFORMATION *child)
{
    wchar_t exe[32768], command[160];
    const DWORD length = GetModuleFileNameW(NULL, exe, 32768);
    PURR_CHECK(length && length < 32768);
    swprintf(command, 160, L"purr_platform_own_files a_program_started_meanwhile_does_not_hold_a_file --files-done=%llu",
             (unsigned long long)(uintptr_t)done);
    FILE *f = fopen(path, mode);
    PURR_CHECK(f != NULL);
    if (!f) return false;
    fputs("the game", f);
    STARTUPINFOW startup = {.cb = sizeof startup};
    const bool started = CreateProcessW(exe, command, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &startup, child);
    PURR_CHECK(started);
    fclose(f);
    const bool gone = DeleteFileA(path);
    PURR_CHECK(!started || WaitForSingleObject(child->hProcess, 0) == WAIT_TIMEOUT); // It runs still
    return gone;
}

PURR_TEST(a_program_started_meanwhile_does_not_hold_a_file)
{
    const wchar_t *arg = wcsstr(GetCommandLineW(), L" --files-done=");
    if (arg) {
        HANDLE done = (HANDLE)(uintptr_t)wcstoull(arg + wcslen(L" --files-done="), NULL, 10);
        PURR_CHECK(WaitForSingleObject(done, 60000) == WAIT_OBJECT_0);
        return;
    }
    SECURITY_ATTRIBUTES theirs = {.nLength = sizeof theirs, .bInheritHandle = TRUE};
    HANDLE done = CreateEventW(&theirs, TRUE, FALSE, NULL);
    PURR_REQUIRE(done != NULL);
    PROCESS_INFORMATION child[2] = {0};
    PURR_CHECK(let_go_of("own_files_mine.tmp", "wb" PURR_OWN_FILE, done, &child[0]));
    PURR_CHECK(!let_go_of("own_files_theirs.tmp", "wb", done, &child[1])); // What it's for: C's own is held
    SetEvent(done);
    for (int i = 0; i < 2; i++) {
        if (!child[i].hProcess) continue;
        PURR_CHECK(WaitForSingleObject(child[i].hProcess, 60000) == WAIT_OBJECT_0);
        CloseHandle(child[i].hThread);
        CloseHandle(child[i].hProcess);
    }
    CloseHandle(done);
    DeleteFileA("own_files_theirs.tmp");
}

static DWORD WINAPI let_go_soon(void *holding)
{
    Sleep(300);
    CloseHandle(holding);
    return 0;
}

PURR_TEST(a_library_another_program_has_open_is_waited_for)
{
    char system[MAX_PATH], from[MAX_PATH + 16], why[512] = "";
    PURR_REQUIRE(GetSystemDirectoryA(system, sizeof system) != 0);
    snprintf(from, sizeof from, "%s\\version.dll", system);
    const char *path = "own_files_library.dll";
    PURR_REQUIRE(CopyFileA(from, path, FALSE));
    const DWORD all = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    HANDLE holding = CreateFileA(path, GENERIC_WRITE, all, NULL, OPEN_EXISTING, 0, NULL);
    PURR_REQUIRE(holding != INVALID_HANDLE_VALUE);
    PURR_CHECK(LoadLibraryA(path) == NULL && GetLastError() == ERROR_SHARING_VIOLATION);
    HANDLE letting_go = CreateThread(NULL, 0, let_go_soon, holding, 0, NULL);
    PURR_REQUIRE(letting_go != NULL);
    void *library = purr_embed_open_library(path, why, sizeof why);
    PURR_CHECK(library && !why[0]);
    PURR_CHECK(purr_embed_find(library, "GetFileVersionInfoSizeW") != NULL);
    if (library) FreeLibrary((HMODULE)library);
    WaitForSingleObject(letting_go, INFINITE);
    CloseHandle(letting_go);

    // One that is never let go is said, with why
    holding = CreateFileA(path, GENERIC_WRITE, all, NULL, OPEN_EXISTING, 0, NULL);
    PURR_REQUIRE(holding != INVALID_HANDLE_VALUE);
    PURR_CHECK(!purr_embed_open_library(path, why, sizeof why) && why[0]);
    CloseHandle(holding);
    DeleteFileA(path);
    // ...and one that isn't there at once
    const ULONGLONG since = GetTickCount64();
    PURR_CHECK(!purr_embed_open_library("own_files_none.dll", why, sizeof why) && why[0]);
    PURR_CHECK(GetTickCount64() - since < 1000u);
}
#else
PURR_TEST(a_library_that_is_not_there_is_said)
{
    char why[512] = "";
    PURR_CHECK(!purr_embed_open_library("./own_files_none.so", why, sizeof why) && why[0]);
}
#endif
