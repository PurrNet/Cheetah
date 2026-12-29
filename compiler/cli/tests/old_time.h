#pragma once

// A file written with other bytes of the same number and its old time put back, as a tool that restores files' times
// leaves it. Include after _DEFAULT_SOURCE: macOS hides struct stat's times under _POSIX_C_SOURCE.

#include <stdbool.h>
#include <stddef.h>

#include "sys.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#endif

static inline bool written_with_old_time(const char *path, const void *data, const size_t size)
{
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA was;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &was) || !sys_write_file(path, data, size)) return false;
    const HANDLE file = CreateFileA(path, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return false;
    const bool set = SetFileTime(file, NULL, NULL, &was.ftLastWriteTime) != 0;
    CloseHandle(file);
    return set;
#else
    struct stat was;
    if (stat(path, &was) != 0 || !sys_write_file(path, data, size)) return false;
#ifdef __APPLE__
    const struct timespec times[2] = {was.st_atimespec, was.st_mtimespec};
#else
    const struct timespec times[2] = {was.st_atim, was.st_mtim};
#endif
    return utimensat(AT_FDCWD, path, times, 0) == 0;
#endif
}
