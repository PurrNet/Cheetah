#ifndef PURR_OWN_FILE_H
#define PURR_OWN_FILE_H

// Files of this process alone, as own_socket.h has sockets, by paths in UTF-8. Windows hands a program that starts every
// handle that may be inherited at that moment, and one of fopen's may be: a file open just then stays open for as long as
// that program runs, and is neither loaded, replaced nor removed meanwhile. The engine a game is inside of starts programs
// whenever it likes, `purr edits` for as long as a match. So every file here is opened by purr_own_file_open, or with
// PURR_OWN_FILE after its mode. Elsewhere an open file is in nobody's way (purr/internal/held_file.h), and it is nothing.
//
// Windows' calls that take a char * read it in the program's code page. That's UTF-8 in a program purr links, and not in
// the engine a game is inside of, whose paths are UTF-8 all the same: one with an é or 雪 in it would name nothing there.

#include <stdbool.h>
#include <stdio.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#define PURR_OWN_FILE "N"
#define PURR_OWN_FILE_WIDE L"N"
#else
#define PURR_OWN_FILE ""
#endif

enum { PURR_OWN_PATH = 4096 }; // The longest path, its end included

#ifdef _WIN32
// `path` as the calls that take a wchar_t * have it, in `out` (PURR_OWN_PATH). One that isn't UTF-8 is in the program's code
// page, as an argument on a Windows from before 2019 is.
static inline bool purr_own_path(const char *path, wchar_t *out)
{
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, out, PURR_OWN_PATH) > 0
        || (GetLastError() == ERROR_NO_UNICODE_TRANSLATION && MultiByteToWideChar(CP_ACP, 0, path, -1, out, PURR_OWN_PATH) > 0);
}
#endif

// fopen, for "rb" or "wb"
static inline FILE *purr_own_file_open(const char *path, const char *mode)
{
#ifdef _WIN32
    wchar_t wide[PURR_OWN_PATH];
    if (!purr_own_path(path, wide)) return NULL;
    return _wfopen(wide, mode[0] == 'w' ? L"wb" PURR_OWN_FILE_WIDE : L"rb" PURR_OWN_FILE_WIDE);
#else
    return fopen(path, mode);
#endif
}

static inline void purr_own_file_remove(const char *path)
{
#ifdef _WIN32
    wchar_t wide[PURR_OWN_PATH];
    if (purr_own_path(path, wide)) DeleteFileW(wide);
#else
    remove(path);
#endif
}

#endif
