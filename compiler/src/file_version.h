#pragma once

// A number for a file as it is now, to tell later whether anything has been done to it: when its bytes were last
// written, and when the system last saw it change in any way. A program can put the first back (tools that restore
// files' times do), and not the second. It is no time: only whether two are the same means anything.
// For the .c files of folders.h and sys.h, which ask the system. On Windows, include after windows.h.

#include <stdbool.h>

static inline unsigned long long file_version_of(const unsigned long long written, const unsigned long long changed)
{
    // A file system that keeps no second time says 0, and the first is all there is
    return written ^ (changed * 0x9E3779B97F4A7C15ull);
}

#ifdef _WIN32
// Asks an open file, which FILE_READ_ATTRIBUTES is enough for. False where it can't be told.
static inline bool file_version_ask(const HANDLE file, unsigned long long *size, unsigned long long *version, bool *is_folder)
{
    FILE_BASIC_INFO basic;
    FILE_STANDARD_INFO standard;
    if (!GetFileInformationByHandleEx(file, FileBasicInfo, &basic, sizeof basic)
        || !GetFileInformationByHandleEx(file, FileStandardInfo, &standard, sizeof standard)) return false;
    *size = (unsigned long long)standard.EndOfFile.QuadPart;
    *version = file_version_of((unsigned long long)basic.LastWriteTime.QuadPart, (unsigned long long)basic.ChangeTime.QuadPart);
    *is_folder = (basic.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    return true;
}

#define FILE_VERSION_SHARE (FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE)
#else
#include <sys/stat.h>

static inline unsigned long long file_version_of_stat(const struct stat *info)
{
#ifdef __APPLE__
    const struct timespec written = info->st_mtimespec, changed = info->st_ctimespec;
#else
    const struct timespec written = info->st_mtim, changed = info->st_ctim;
#endif
    return file_version_of((unsigned long long)written.tv_sec * 1000000000u + (unsigned long long)written.tv_nsec,
                           (unsigned long long)changed.tv_sec * 1000000000u + (unsigned long long)changed.tv_nsec);
}
#endif
