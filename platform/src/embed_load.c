// purr/embed_load.h

#if !defined(_WIN32) && !defined(_DEFAULT_SOURCE)
#define _DEFAULT_SOURCE // stat's st_mtim under strict C
#endif

#include "purr/embed_load.h"
#include "own_file.h"

#if !defined(__wasm__) // A page loads no library: the host is in its program
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "purr/internal/held_file.h"
#define EMBED_NAME "purr_embed"
#define EMBED_END ".dll"
#else
#include <dlfcn.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#define EMBED_NAME "libpurr_embed"
#ifdef __APPLE__
#define EMBED_END ".dylib"
#else
#define EMBED_END ".so"
#endif
#endif

enum { PATH_BYTES = 4096 };

#ifdef _WIN32
static bool wide(const char *utf8, wchar_t *out)
{
    return MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out, PATH_BYTES) > 0;
}

// The system's words for `code`, on one line with no full stop
static void system_words(const DWORD code, char *out, const size_t capacity)
{
    wchar_t text[512];
    const DWORD n = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, code, 0, text,
                                   (DWORD)(sizeof text / sizeof text[0]), NULL);
    int size = n ? WideCharToMultiByte(CP_UTF8, 0, text, (int)n, out, (int)capacity - 1, NULL, NULL) : 0;
    if (size <= 0) {
        snprintf(out, capacity, "Windows error %lu", (unsigned long)code);
        return;
    }
    while (size > 0 && strchr("\r\n .", out[size - 1])) size--;
    out[size] = '\0';
}

bool purr_embed_file_stamp(const char *path, uint64_t *stamp)
{
    wchar_t w[PATH_BYTES];
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!wide(path, w) || !GetFileAttributesExW(w, GetFileExInfoStandard, &data)) return false;
    *stamp = (uint64_t)data.ftLastWriteTime.dwHighDateTime << 32 | data.ftLastWriteTime.dwLowDateTime;
    return !(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
}

// A part of its own for each process, then the name: another that starts the same build never loads half a copy
static bool copy_into(const char *from, const char *folder, const char *to, char *why, const size_t capacity)
{
    uint64_t there = 0;
    if (purr_embed_file_stamp(to, &there)) return true; // Copied before: the same build
    char part[PATH_BYTES + 32];
    snprintf(part, sizeof part, "%s.%lu", to, (unsigned long)GetCurrentProcessId());
    wchar_t a[PATH_BYTES], b[PATH_BYTES], p[PATH_BYTES], f[PATH_BYTES];
    bool ok = wide(from, a) && wide(folder, f) && wide(to, b) && wide(part, p) &&
              (CreateDirectoryW(f, NULL) || GetLastError() == ERROR_ALREADY_EXISTS) && CopyFileW(a, p, FALSE);
    if (ok) ok = MoveFileExW(p, b, 0);
    if (ok) return true;
    const DWORD code = GetLastError();
    DeleteFileW(p);
    if (purr_embed_file_stamp(to, &there)) return true; // Another process's, whole
    system_words(code, why, capacity);
    return false;
}

void *purr_embed_open_library(const char *path, char *why, const size_t capacity)
{
    wchar_t w[PATH_BYTES];
    if (!wide(path, w)) {
        system_words(GetLastError(), why, capacity);
        return NULL;
    }
    HMODULE library = NULL;
    DWORD code = 0;
    ULONGLONG since = 0;
    do {
        library = LoadLibraryExW(w, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!library) code = GetLastError();
    } while (!library && purr_held_again(NULL, w, code, &since, PURR_HELD_SHOWN)); // An antivirus reads a new one first
    if (!library) system_words(code, why, capacity);
    return (void *)library;
}

void (*purr_embed_find(void *library, const char *name))(void)
{
    return (void (*)(void))GetProcAddress((HMODULE)library, name);
}
#else
bool purr_embed_file_stamp(const char *path, uint64_t *stamp)
{
    struct stat s;
    if (stat(path, &s) != 0 || !S_ISREG(s.st_mode)) return false;
#ifdef __APPLE__
    *stamp = (uint64_t)s.st_mtimespec.tv_sec * 1000000000u + (uint64_t)s.st_mtimespec.tv_nsec;
#else
    *stamp = (uint64_t)s.st_mtim.tv_sec * 1000000000u + (uint64_t)s.st_mtim.tv_nsec;
#endif
    return true;
}

static bool copy_into(const char *from, const char *folder, const char *to, char *why, const size_t capacity)
{
    uint64_t there = 0;
    if (purr_embed_file_stamp(to, &there)) return true; // Copied before: the same build
    char part[PATH_BYTES + 32];
    snprintf(part, sizeof part, "%s.%ld", to, (long)getpid()); // Its own, so none loads another's half a copy
    bool ok = mkdir(folder, 0777) == 0 || errno == EEXIST;
    FILE *in = ok ? fopen(from, "rb") : NULL;
    FILE *out = in ? fopen(part, "wb") : NULL;
    ok = out != NULL;
    char bytes[65536];
    size_t n = 0;
    while (ok && (n = fread(bytes, 1, sizeof bytes, in)) > 0) ok = fwrite(bytes, 1, n, out) == n;
    if (ok) ok = !ferror(in);
    if (in) fclose(in);
    if (out && fclose(out) != 0) ok = false;
    if (ok) ok = rename(part, to) == 0;
    if (!ok) {
        snprintf(why, capacity, "%s", strerror(errno));
        remove(part);
    }
    return ok;
}

void *purr_embed_open_library(const char *path, char *why, const size_t capacity)
{
    void *library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!library) snprintf(why, capacity, "%s", dlerror());
    return library;
}

void (*purr_embed_find(void *library, const char *name))(void)
{
    void *found = dlsym(library, name);
    void (*function)(void) = NULL;
    memcpy(&function, &found, sizeof found);
    return function;
}
#endif

// Every function of purr/embed.h in `library`, which messages call `name`: false where another purr built it
static bool find_all(void *library, const char *name, const char *build, purr_embed_api *out, char *why, const size_t capacity)
{
    void (*found)(void) = purr_embed_find(library, "purr_embed_abi");
    if (found) memcpy(&out->abi, &found, sizeof found);
    const unsigned abi = out->abi ? out->abi() : 0;
    if (abi != PURR_EMBED_ABI) {
        snprintf(why, capacity, "%s was built by another version of purr (embed ABI %u, not %u). Update the plugin and purr to "
                 "matching versions, then build the game again. %s", name, abi, (unsigned)PURR_EMBED_ABI, build);
        memset(out, 0, sizeof *out);
        return false;
    }
    char lacks[512] = "";
    size_t at = 0;
#define PURR_EMBED_FIND_OPTIONAL(name)                \
    found = purr_embed_find(library, "purr_embed_" #name); \
    memcpy(&out->name, &found, sizeof found);
#define PURR_EMBED_FIND_AS(field, name)                                                                                  \
    found = purr_embed_find(library, "purr_embed_" #name);                                                               \
    memcpy(&out->field, &found, sizeof found);                                                                           \
    if (!found && at < sizeof lacks) at += (size_t)snprintf(lacks + at, sizeof lacks - at, "%spurr_embed_" #name, at ? ", " : "");
#define PURR_EMBED_FIND(name) PURR_EMBED_FIND_AS(name, name)
    PURR_EMBED_API(PURR_EMBED_FIND)
    PURR_EMBED_API_NAMED(PURR_EMBED_FIND_AS)
    PURR_EMBED_API_OPTIONAL(PURR_EMBED_FIND_OPTIONAL)
#undef PURR_EMBED_FIND
#undef PURR_EMBED_FIND_AS
#undef PURR_EMBED_FIND_OPTIONAL
    if (at) {
        snprintf(why, capacity, "%s lacks %s, so another version of purr built it. Build the game again with the plugin's "
                 "purr. %s", name, lacks, build);
        memset(out, 0, sizeof *out);
        return false;
    }
    return true;
}

bool purr_embed_load_named(const char *name, const char *build, purr_embed_api *out, void **library, char *why, const size_t capacity)
{
    memset(out, 0, sizeof *out);
    char words[512] = "";
    *library = purr_embed_open_library(name, words, sizeof words);
    if (!*library) {
        snprintf(why, capacity, "Can't load %s: %s. %s", name, words, build);
        return false;
    }
    return find_all(*library, name, build, out, why, capacity);
}

// `folder`/`name`, with room after it for the longest name put after a folder here
static bool path_of(const char *folder, const char *name, char *out, char *why, const size_t capacity)
{
    const bool fits = strlen(folder) + 96 <= PATH_BYTES;
    if (fits) snprintf(out, PATH_BYTES, "%s/%s", folder, name);
    else snprintf(why, capacity, "The game's folder has too long a path. Move the project to a shorter one.");
    return fits;
}

bool purr_embed_load(const char *folder, const char *build, purr_embed_api *out, char *why, const size_t capacity)
{
    memset(out, 0, sizeof *out);
    char built[PATH_BYTES], copies[PATH_BYTES], load[PATH_BYTES], words[512] = "";
    uint64_t stamp = 0, there = 0;
    if (!path_of(folder, "game" EMBED_END, load, why, capacity)) return false;
    snprintf(built, sizeof built, "%s/" EMBED_NAME EMBED_END, folder);
    if (!purr_embed_file_stamp(built, &stamp)) {
        snprintf(why, capacity, "%s is missing, so the game isn't built. %s", built, build);
        return false;
    }
    if (purr_embed_file_stamp(load, &there)) { // Shipped: no build replaces it
        memcpy(load, built, sizeof load);
    } else {
        snprintf(copies, sizeof copies, "%s/loaded", folder);
        snprintf(load, sizeof load, "%s/loaded/" EMBED_NAME "-%llu" EMBED_END, folder, (unsigned long long)stamp);
        if (!copy_into(built, copies, load, words, sizeof words)) {
            snprintf(why, capacity, "Can't copy %s into %s: %s. Check that the project's folder can be written.", built, copies, words);
            return false;
        }
    }
    void *library = purr_embed_open_library(load, words, sizeof words);
    if (!library) {
        snprintf(why, capacity, "Can't load %s: %s. Build the game again. %s", load, words, build);
        return false;
    }
    return find_all(library, built, build, out, why, capacity);
}

bool purr_embed_load_shipped(const char *folder, const char *build, const purr_embed_api *api, const purr_host_game **game,
                             char *why, const size_t capacity)
{
    *game = NULL;
    char path[PATH_BYTES], words[512] = "";
    uint64_t stamp = 0;
    if (!path_of(folder, "game" EMBED_END, path, why, capacity)) return false;
    if (!purr_embed_file_stamp(path, &stamp)) return true;
    void *library = purr_embed_open_library(path, words, sizeof words);
    if (!library) {
        snprintf(why, capacity, "Can't load the game library %s (%s). It may need another library beside it. %s", path, words, build);
        return false;
    }
    const purr_host_game *(*entry)(void);
    const char *(*made_by)(void);
    void (*found)(void) = purr_embed_find(library, "purr_host_library");
    memcpy(&entry, &found, sizeof found);
    found = purr_embed_find(library, "purr_host_library_made_by");
    memcpy(&made_by, &found, sizeof found);
    const purr_host_game *its = entry ? entry() : NULL;
    if (!its) {
        snprintf(why, capacity, "%s isn't a game library. %s", path, build);
        return false;
    }
    const char *games = made_by ? made_by() : NULL, *hosts = api->built_by();
    if (hosts && (!games || strcmp(games, hosts) != 0)) {
        snprintf(why, capacity, "%s was built by purr %s, but the files beside it by purr %s. Replace the whole folder. %s", path,
                 games ? games : "(unknown version)", hosts, build);
        return false;
    }
    *game = its;
    return true;
}

static FILE *open_to_read(const char *path)
{
#ifdef _WIN32
    wchar_t w[PATH_BYTES];
    return wide(path, w) ? _wfopen(w, L"rb" PURR_OWN_FILE_WIDE) : NULL;
#else
    return fopen(path, "rb");
#endif
}

bool purr_embed_read_pack(const char *folder, const char *build, uint8_t **pack, size_t *size, char *why, const size_t capacity)
{
    *pack = NULL;
    *size = 0;
    char path[PATH_BYTES];
    uint64_t stamp = 0;
    if (!path_of(folder, "pack", path, why, capacity)) return false;
    if (!purr_embed_file_stamp(path, &stamp)) return true;
    FILE *in = open_to_read(path);
    uint8_t *bytes = NULL;
    size_t have = 0, room = 0;
    bool ok = in != NULL;
    while (ok) {
        if (have == room) {
            room = room ? room * 2 : 1u << 20;
            uint8_t *grown = realloc(bytes, room);
            ok = grown != NULL;
            if (!ok) break;
            bytes = grown;
        }
        const size_t n = fread(bytes + have, 1, room - have, in);
        if (n == 0) break;
        have += n;
    }
    ok = ok && !ferror(in);
    if (in) fclose(in);
    if (!ok) {
        free(bytes);
        snprintf(why, capacity, "Can't read %s, the game's assets. %s", path, build);
        return false;
    }
    *pack = bytes;
    *size = have;
    return true;
}
#endif
