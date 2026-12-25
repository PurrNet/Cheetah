#pragma once

// Windows neither replaces nor cuts a file another program has open, nor writes one whose reader shares reading alone,
// and whatever looks at a file that was just written has it open for a moment: an editor, a dev server, the compiler
// before this one, antivirus with every new file. So what Windows refused for that is asked again until the file is let
// go. Elsewhere an open file is in nobody's way, and nothing here is needed.

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <stdbool.h>
#include <windows.h>

// How long a file is waited for, in milliseconds: antivirus on a busy machine has one for seconds
#define PURR_HELD_MOST 10000u
// ...and by a program whose window stands still meanwhile: an engine that loads the game's library
#define PURR_HELD_SHOWN 2000u

// Whether to ask Windows again, once this has waited a moment, for what it refused with `why` (GetLastError, or
// _doserrno after one of C's calls) at the file `wide`, or `path` where that is NULL. `*since`, 0 before the first
// time, is when that was: no once `most` milliseconds have gone by. No at once for any other reason, and for a folder
// or a read-only file, which no waiting changes.
static inline bool purr_held_again(const char *path, const wchar_t *wide, const DWORD why, ULONGLONG *since, DWORD most)
{
    if (why == ERROR_ACCESS_DENIED) {
        const DWORD attributes = wide ? GetFileAttributesW(wide) : GetFileAttributesA(path);
        if (attributes != INVALID_FILE_ATTRIBUTES) {
            if (attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_READONLY)) return false;
        } else if (GetLastError() != ERROR_ACCESS_DENIED && most > 200u) {
            most = 200u; // It isn't there: it was being removed until just now, or its folder can't be written to
        }
    } else if (why != ERROR_SHARING_VIOLATION && why != ERROR_LOCK_VIOLATION && why != ERROR_USER_MAPPED_FILE) {
        return false;
    }
    const ULONGLONG now = GetTickCount64();
    if (!*since) *since = now;
    if (now - *since >= most + 16u) return false; // (The count goes on in steps of 16)
    Sleep(20);
    return true;
}

#endif
