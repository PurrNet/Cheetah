// The purr a release names, fetched (get_purr.h). The archive comes into `<folder>.part`, asked for again from where it
// ends; its size and SHA-256 are held to what the release names; it's unpacked into `<folder>.unpacking`, and that folder
// is renamed to purr's, so a folder of that name is whole. `<folder>.lock`, which the system frees with its program, lets
// one program at a time do it: another waits, and goes on where the first left off.
//
// Paths go to the system in its own Unicode: this runs in other programs, whose C library has theirs in a code page.

#if !defined(_WIN32) && !defined(__APPLE__)
#define _GNU_SOURCE // dladdr, flock
#endif

#include "get_purr.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#endif

#include "http.h"
#include "purr/page.h"
#include "purr/sha256.h"
#include "rtc/rtc.h"
#include "unpack.h"

#include "get_purr_words.inc"

#define PATHS 4096u
#define WHY 1536u

struct purr_get {
    const fetch_engine *engine;
    char version[64], hash[65];
    char url[1024], folder[PATHS], command[PATHS], part[PATHS], unpacked[PATHS], lock[PATHS];
    uint64_t bytes;
    uint32_t wait_ms, silence_ms;
    // Under the lock
    purr_get_phase phase;
    uint64_t got;
    char words[4096];
    bool running;  // Its thread is there
    bool stops;    // ...and is to end
    bool over;     // ...and then to begin again
    bool nobodys;  // ...and is the last to have it
};

// ---------------------------------------------------------------------------
// The system's: a lock, a wait, the environment, files

#ifdef _WIN32
static SRWLOCK gate = SRWLOCK_INIT;
static void enter(void) { AcquireSRWLockExclusive(&gate); }
static void leave(void) { ReleaseSRWLockExclusive(&gate); }
static void rest(const uint32_t ms) { Sleep(ms); }

// A path as the system takes it at any length: whole, and past the reading that ends at 260 letters.
static wchar_t *wide(const char *path)
{
    wchar_t *given = purr_alloc((strlen(path) + 1u) * sizeof *given);
    MultiByteToWideChar(CP_UTF8, 0, path, -1, given, (int)strlen(path) + 1);
    const DWORD room = GetFullPathNameW(given, 0, NULL, NULL) + 8u;
    wchar_t *out = purr_alloc(room * sizeof *out);
    const DWORD size = GetFullPathNameW(given, room - 8u, out + 8, NULL);
    free(given);
    out[size + 8u] = 0;
    const bool plain = out[8] == L'\\' && out[9] == L'\\' && (out[10] == L'?' || out[10] == L'.');
    const bool share = !plain && out[8] == L'\\' && out[9] == L'\\';
    const wchar_t *before = plain ? L"" : share ? L"\\\\?\\UNC" : L"\\\\?\\";
    const size_t skipped = share ? 1u : 0u, length = wcslen(before);
    memmove(out, before, length * sizeof *out);
    memmove(out + length, out + 8 + skipped, (size + 1u - skipped) * sizeof *out);
    return out;
}

static void environment(const char *name, char *out, const size_t size)
{
    wchar_t wanted[64], value[PATHS];
    MultiByteToWideChar(CP_UTF8, 0, name, -1, wanted, 64);
    const DWORD n = GetEnvironmentVariableW(wanted, value, PATHS);
    out[0] = 0;
    if (n && n < PATHS) WideCharToMultiByte(CP_UTF8, 0, value, -1, out, (int)size, NULL, NULL);
}

static bool file_size(const char *path, uint64_t *size)
{
    wchar_t *w = wide(path);
    WIN32_FILE_ATTRIBUTE_DATA is;
    const bool ok = GetFileAttributesExW(w, GetFileExInfoStandard, &is) && !(is.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
    free(w);
    *size = ok ? (uint64_t)is.nFileSizeHigh << 32 | is.nFileSizeLow : 0;
    return ok;
}

static FILE *open_file(const char *path, const char *mode)
{
    wchar_t *w = wide(path), how[8];
    MultiByteToWideChar(CP_UTF8, 0, mode, -1, how, 8);
    FILE *f = _wfopen(w, how);
    free(w);
    return f;
}

static bool folder_there(const wchar_t *w)
{
    const DWORD is = GetFileAttributesW(w);
    return is != INVALID_FILE_ATTRIBUTES && is & FILE_ATTRIBUTE_DIRECTORY;
}

static bool make_wide(wchar_t *w)
{
    if (CreateDirectoryW(w, NULL) || folder_there(w)) return true;
    wchar_t *cut = GetLastError() == ERROR_PATH_NOT_FOUND ? wcsrchr(w, L'\\') : NULL;
    if (!cut || cut <= w + 4) return false;
    *cut = 0;
    const bool parent = make_wide(w);
    *cut = L'\\';
    return parent && (CreateDirectoryW(w, NULL) || folder_there(w));
}

static bool make_folders(const char *path)
{
    wchar_t *w = wide(path);
    const bool ok = make_wide(w);
    free(w);
    return ok;
}

static void delete_file(const char *path)
{
    wchar_t *w = wide(path);
    DeleteFileW(w);
    free(w);
}

static bool rename_folder(const char *from, const char *to)
{
    wchar_t *a = wide(from), *b = wide(to);
    const bool ok = MoveFileExW(a, b, 0);
    free(a);
    free(b);
    return ok;
}

static void delete_wide(const wchar_t *folder)
{
    const size_t size = wcslen(folder) + MAX_PATH + 3u;
    wchar_t *path = purr_alloc(size * sizeof *path);
    swprintf(path, size, L"%ls\\*", folder);
    WIN32_FIND_DATAW found;
    const HANDLE list = FindFirstFileW(path, &found);
    if (list != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(found.cFileName, L".") || !wcscmp(found.cFileName, L"..")) continue;
            swprintf(path, size, L"%ls\\%ls", folder, found.cFileName);
            if (found.dwFileAttributes & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
            if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW(path);
            else if (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) RemoveDirectoryW(path); // The link, not what it's to
            else delete_wide(path);
        } while (FindNextFileW(list, &found));
        FindClose(list);
    }
    RemoveDirectoryW(folder);
    free(path);
}

static void delete_folder(const char *path)
{
    wchar_t *w = wide(path);
    if (folder_there(w)) delete_wide(w);
    free(w);
}

static void set_mode(const char *path, const uint32_t mode)
{
    (void)path;
    (void)mode;
}

typedef HANDLE held;
#define HELD_NONE INVALID_HANDLE_VALUE
// 1 once it's ours, 0 while it's another program's, -1 where it can't be had
static int hold(const char *path, held *out)
{
    wchar_t *w = wide(path);
    *out = CreateFileW(w, GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, NULL);
    const DWORD error = GetLastError();
    free(w);
    if (*out != HELD_NONE) return 1;
    return error == ERROR_SHARING_VIOLATION ? 0 : -1;
}
static void let_go(const held h)
{
    if (h != HELD_NONE) CloseHandle(h);
}
#else
static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static void enter(void) { pthread_mutex_lock(&gate); }
static void leave(void) { pthread_mutex_unlock(&gate); }
static void rest(const uint32_t ms)
{
    const struct timespec t = {(time_t)(ms / 1000u), (long)(ms % 1000u) * 1000000L};
    nanosleep(&t, NULL);
}

static void environment(const char *name, char *out, const size_t size)
{
    const char *value = getenv(name);
    snprintf(out, size, "%s", value ? value : "");
}

static bool file_size(const char *path, uint64_t *size)
{
    struct stat is;
    const bool ok = stat(path, &is) == 0 && S_ISREG(is.st_mode);
    *size = ok ? (uint64_t)is.st_size : 0;
    return ok;
}

static FILE *open_file(const char *path, const char *mode) { return fopen(path, mode); }

static bool folder_there(const char *path)
{
    struct stat is;
    return stat(path, &is) == 0 && S_ISDIR(is.st_mode);
}

static bool make_folders(const char *path)
{
    if (mkdir(path, 0777) == 0 || folder_there(path)) return true;
    const char *cut = errno == ENOENT ? strrchr(path, '/') : NULL;
    if (!cut || cut == path) return false;
    char *parent = purr_alloc((size_t)(cut - path) + 1u);
    memcpy(parent, path, (size_t)(cut - path));
    parent[cut - path] = 0;
    const bool made = make_folders(parent);
    free(parent);
    return made && (mkdir(path, 0777) == 0 || folder_there(path));
}

static void delete_file(const char *path) { unlink(path); }
static bool rename_folder(const char *from, const char *to) { return rename(from, to) == 0; }

static void delete_folder(const char *path)
{
    DIR *list = opendir(path);
    if (!list) return;
    for (const struct dirent *e; (e = readdir(list));) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        const size_t size = strlen(path) + strlen(e->d_name) + 2u;
        char *at = purr_alloc(size);
        snprintf(at, size, "%s/%s", path, e->d_name);
        struct stat is;
        if (lstat(at, &is) == 0 && S_ISDIR(is.st_mode)) delete_folder(at);
        else unlink(at);
        free(at);
    }
    closedir(list);
    rmdir(path);
}

static void set_mode(const char *path, const uint32_t mode) { chmod(path, (mode_t)mode); }

typedef int held;
#define HELD_NONE (-1)
static int hold(const char *path, held *out)
{
    *out = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0666);
    if (*out < 0) return -1;
    // A file system with no locks refuses otherwise: it goes on without, as the folder's rename decides
    if (flock(*out, LOCK_EX | LOCK_NB) == 0 || (errno != EWOULDBLOCK && errno != EINTR)) return 1;
    close(*out);
    *out = HELD_NONE;
    return 0;
}
// The file stays: one that's deleted could be held by two, the one that had it open and the one that made it again
static void let_go(const held h)
{
    if (h != HELD_NONE) close(h);
}
#endif

static bool is_file(const char *path)
{
    uint64_t size;
    return file_size(path, &size);
}

static uint64_t size_of(const char *path)
{
    uint64_t size;
    file_size(path, &size);
    return size;
}

// ---------------------------------------------------------------------------
// The release

#if defined(__aarch64__) || defined(_M_ARM64)
#define CPU "arm64"
#else
#define CPU "x64"
#endif
#if defined(_WIN32)
#define SYSTEM "windows"
#define PROGRAM "purr.exe"
#elif defined(__APPLE__)
#define SYSTEM "macos"
#define PROGRAM "purr"
#else
#define SYSTEM "linux"
#define PROGRAM "purr"
#endif

// The user's local application data, as .NET's LocalApplicationData names it, so every engine's purr is one folder.
static void local_data(char *out, const size_t size)
{
#ifdef _WIN32
    environment("LOCALAPPDATA", out, size);
#else
#ifndef __APPLE__
    environment("XDG_DATA_HOME", out, size);
    if (out[0]) return;
#endif
    char home[PATHS - 64u];
    environment("HOME", home, sizeof home);
    snprintf(out, size, "%s/.local/share", home);
#endif
}

static void replace(char *text, const size_t size, const char *what, const char *with)
{
    for (char *at = text; (at = strstr(at, what));) {
        const size_t old = strlen(what), new = strlen(with), after = strlen(at + old) + 1u;
        if ((size_t)(at - text) + new + after > size) return;
        memmove(at + new, at + old, after);
        memcpy(at, with, new);
        at += new;
    }
}

static bool archive_of(const rtc_json archives, const char *host, rtc_json *out)
{
    bool found = false;
    rtc_json one;
    for (const char *at = NULL; rtc_json_next(archives, &at, &one);) {
        char its[64];
        if (rtc_json_string(rtc_json_get(one, "host"), its, sizeof its) && strcmp(its, host) == 0) {
            *out = one;
            found = true;
        }
    }
    return found;
}

static void read_release(purr_get *g, const purr_get_release *release)
{
    const char *text = release->text ? release->text : "", *host = SYSTEM "-" CPU;
    text += strspn(text, " \t\r\n");
    if (!*text) return;
    const rtc_json whole = rtc_json_of(text, strlen(text));
    const rtc_json archives = rtc_json_get(whole, "archives");
    const char *at = NULL;
    rtc_json archive;
    if (!archives.text) {
        g->phase = PURR_GET_MISSING;
        says_unread(g->words, sizeof g->words, g->engine);
        return;
    }
    if (!rtc_json_next(archives, &at, &archive)) return;
    // An x64 purr runs on Windows on Arm
    if (!archive_of(archives, host, &archive)
        && !(strcmp(host, "windows-arm64") == 0 && archive_of(archives, "windows-x64", &archive))) {
        g->phase = PURR_GET_MISSING;
        says_missing(g->words, sizeof g->words, g->engine, g->version, host);
        return;
    }
    char name[256] = "", hash[80] = "";
    double bytes = 0.0;
    rtc_json_string(rtc_json_get(archive, "name"), name, sizeof name);
    rtc_json_string(rtc_json_get(archive, "sha256"), hash, sizeof hash);
    rtc_json_number(rtc_json_get(archive, "bytes"), &bytes);
    const char *digits = hash + strspn(hash, " \t\r\n");
    if (strspn(digits, "0123456789abcdefABCDEF") != 64 || digits[64 + strspn(digits + 64, " \t\r\n")] || !(bytes >= 1.0 && bytes < 1e15)
        || !name[0] || strpbrk(name, "/\\")) {
        g->phase = PURR_GET_MISSING;
        says_invalid(g->words, sizeof g->words, g->engine, host);
        return;
    }
    for (int i = 0; i < 64; i++) g->hash[i] = (char)(digits[i] >= 'A' && digits[i] <= 'F' ? digits[i] + 32 : digits[i]);
    g->bytes = (uint64_t)bytes;

    environment("PURR_RELEASES", g->url, sizeof g->url);
    if (!g->url[0]) rtc_json_string(rtc_json_get(whole, "source"), g->url, sizeof g->url);
    if (!strstr(g->url, "{name}")) {
        size_t n = strlen(g->url);
        while (n && g->url[n - 1] == '/') n--;
        snprintf(g->url + n, sizeof g->url - n, "/v{version}/{name}");
    }
    replace(g->url, sizeof g->url, "{version}", g->version);
    replace(g->url, sizeof g->url, "{name}", name);

    char root[PATHS - 128u];
    environment("PURR_TOOLCHAINS", root, sizeof root);
    if (!root[0]) {
        char local[PATHS - 192u];
        local_data(local, sizeof local);
        snprintf(root, sizeof root, "%s/PurrNet/Cheetah/purr", local);
    }
#ifdef _WIN32
    for (char *c = root; *c; c++)
        if (*c == '\\') *c = '/';
#endif
    for (size_t n = strlen(root); n > 1 && root[n - 1] == '/'; n--) root[n - 1] = 0;
    snprintf(g->folder, sizeof g->folder, "%s/%s-%.12s", root, g->version, g->hash);
    snprintf(g->command, sizeof g->command, "%.*s/bin/" PROGRAM, (int)(PATHS - 32u), g->folder);
    snprintf(g->part, sizeof g->part, "%.*s.part", (int)(PATHS - 32u), g->folder);
    snprintf(g->unpacked, sizeof g->unpacked, "%.*s.unpacking", (int)(PATHS - 32u), g->folder);
    snprintf(g->lock, sizeof g->lock, "%.*s.lock", (int)(PATHS - 32u), g->folder);
    g->phase = is_file(g->command) ? PURR_GET_READY : PURR_GET_IDLE;
}

purr_get *purr_get_new(const purr_get_release *release)
{
    purr_get *g = purr_alloc_zeroed(1, sizeof *g);
    g->engine = &fetch_engines[0];
    for (size_t i = 0; i < sizeof fetch_engines / sizeof *fetch_engines; i++)
        if (strcmp(fetch_engines[i].name, release->engine) == 0) g->engine = &fetch_engines[i];
    snprintf(g->version, sizeof g->version, "%s", release->version ? release->version : "");
    g->wait_ms = release->wait_ms ? release->wait_ms : fetch_wait_seconds[0] * 1000u;
    g->silence_ms = FETCH_SILENCE_SECONDS * g->wait_ms / fetch_wait_seconds[0];
    read_release(g, release);
    return g;
}

const char *purr_get_url(const purr_get *g) { return g->url; }
const char *purr_get_folder(const purr_get *g) { return g->folder; }
const char *purr_get_command(const purr_get *g) { return g->command; }

void purr_get_other(const purr_get *g, const char *variable, const char *purr, const char *answer, char *out, const size_t size)
{
    char named[160], has[80] = "";
    snprintf(named, sizeof named, "%s%s", variable ? "The environment variable " : g->engine->setting, variable ? variable : "");
    if (!answer) {
        says_absent(out, size, g->engine, named, purr);
        return;
    }
    // "purr 0.3.0", its first line; one from before `--for` says nothing there
    if (strncmp(answer, "purr ", 5) == 0 && answer[5] >= '0' && answer[5] <= '9')
        snprintf(has, sizeof has, " (%.*s)", 5 + (int)strcspn(answer + 5, " \r\n"), answer);
    says_other(out, size, g->engine, named, purr, has, g->version);
}

// ---------------------------------------------------------------------------
// The fetch, on its thread

static bool stopped(const purr_get *g)
{
    enter();
    const bool stops = g->stops;
    leave();
    return stops;
}

static void set_got(purr_get *g, const uint64_t got)
{
    enter();
    g->got = got;
    leave();
}

// False where it was stopped meanwhile. By the clock: on Windows a rest of 20 ms takes 31.
static bool linger(purr_get *g, const uint32_t ms)
{
    const double ends = rtc_now() + ms * 1e-3;
    for (double left = ms * 1e-3; left > 0.0; left = ends - rtc_now()) {
        if (stopped(g)) return false;
        rest(left < 0.02 ? (uint32_t)(left * 1e3) + 1u : 20u);
    }
    return !stopped(g);
}

typedef struct asking {
    purr_get *g;
    FILE *to;
    uint64_t have, at; // Where it was asked from, and how far it's written
    bool again;        // Asking again may answer otherwise
    char *why;
} asking;

static bool unwanted(void *user) { return stopped(((const asking *)user)->g); }

// "bytes 1000-1999/2000" starts at 1000.
static bool starts_at(const char *range, const uint64_t at)
{
    if (strncmp(range, "bytes ", 6) != 0) return false;
    char *end = NULL;
    const unsigned long long from = strtoull(range + 6, &end, 10);
    return end != range + 6 && *end == '-' && from == at;
}

static bool answered(void *user, const purr_http_head *head)
{
    asking *a = user;
    purr_get *g = a->g;
    const int status = head->status;
    if (status == 416) {
        delete_file(g->part); // What is kept isn't a start of the file there
        a->again = true;
        says_no_resume(a->why, WHY, g->url, a->have);
        return false;
    }
    if (status == 404) says_gone(a->why, WHY, g->url);
    else if (status > 300 && status < 400) says_nowhere(a->why, WHY, g->url, (uint64_t)status);
    else says_status(a->why, WHY, g->url, (uint64_t)status);
    if (status != 200 && status != 206) {
        a->again = status == 408 || status == 429 || status >= 500;
        return false;
    }
    // A server that sends the whole file again, whatever was asked, is taken from the start
    const bool goes_on = status == 206 && a->have && starts_at(head->range, a->have);
    if (status == 206 && a->have && !goes_on) {
        a->again = true;
        says_wrong_part(a->why, WHY, g->url);
        return false;
    }
    a->to = open_file(g->part, goes_on ? "ab" : "wb");
    if (!a->to) {
        says_no_write(a->why, WHY, g->part);
        return false;
    }
    a->at = goes_on ? a->have : 0;
    set_got(g, a->at);
    return true;
}

static bool took(void *user, const uint8_t *data, const size_t size)
{
    asking *a = user;
    if (size > a->g->bytes - a->at) {
        says_longer(a->why, WHY, a->g->url, a->g->bytes);
        a->at = UINT64_MAX;
        return false;
    }
    if (fwrite(data, 1, size, a->to) != size || fflush(a->to) != 0) {
        says_no_write(a->why, WHY, a->g->part);
        return false;
    }
    a->at += size;
    set_got(a->g, a->at);
    return true;
}

// One ask for the archive from `have` on. False, `why` and `again` where it didn't all come.
static bool ask(purr_get *g, const uint64_t have, bool *again, char *why)
{
    asking a = {.g = g, .have = have, .why = why};
    char headers[128] = "User-Agent: PurrNet-Cheetah\r\nAccept-Encoding: identity\r\n";
    if (have) snprintf(headers + strlen(headers), sizeof headers - strlen(headers), "Range: bytes=%llu-\r\n", (unsigned long long)have);
    purr_http h = {.url = g->url, .headers = headers, .redirects = FETCH_REDIRECTS, .secure = strncmp(g->url, "https://", 8) == 0,
                   .proxy = true, .silence = (uint64_t)g->silence_ms * 1000000u, .stop = unwanted, .head = answered, .take = took,
                   .user = &a};
    const purr_http_end end = purr_http_ask(&h);
    if (a.to) fclose(a.to);
    if (a.at == UINT64_MAX) delete_file(g->part); // Another file's
    *again = a.again || end == PURR_HTTP_CUT || end == PURR_HTTP_SILENT || end == PURR_HTTP_NO_HOST || end == PURR_HTTP_NO_ANSWER
          || end == PURR_HTTP_NO_TLS;
    switch (end) {
    case PURR_HTTP_DONE:
        if (a.at == g->bytes) return true;
        *again = true;
        says_cut(why, WHY, g->url, a.at, g->bytes);
        break;
    case PURR_HTTP_CUT: says_cut(why, WHY, g->url, a.to ? a.at : have, g->bytes); break;
    case PURR_HTTP_SILENT: says_silent(why, WHY, g->url, g->silence_ms / 1000u); break;
    case PURR_HTTP_BAD_URL:
        if (strcmp(h.told, g->url) == 0) says_address(why, WHY, g->url);
        else says_insecure(why, WHY, g->url, h.told);
        break;
    case PURR_HTTP_INSECURE: says_insecure(why, WHY, g->url, h.told); break;
    case PURR_HTTP_ROUND: says_round(why, WHY, g->url); break;
    case PURR_HTTP_NO_HOST: says_unreachable(why, WHY, g->url, "unknown host name"); break;
    case PURR_HTTP_NO_ANSWER: says_unreachable(why, WHY, g->url, "connection refused"); break;
    case PURR_HTTP_BAD_PROXY:
        says_unreachable(why, WHY, g->url, "the proxy that https_proxy, http_proxy or all_proxy names refused it, or isn't an http one");
        break;
    case PURR_HTTP_NO_TLS: says_no_tls(why, WHY, g->url); break;
    case PURR_HTTP_NO_OPENSSL: says_no_openssl(why, WHY, g->url); break;
    case PURR_HTTP_STOPPED:
    case PURR_HTTP_LEFT: break; // Said where it left
    }
    return false;
}

// The archive into the .part file, from where it ends.
static bool download(purr_get *g, char *why)
{
    uint32_t failed = 0; // Asks in a row that gained nothing
    while (!stopped(g)) {
        uint64_t have = size_of(g->part);
        if (have > g->bytes) {
            delete_file(g->part);
            have = 0;
        }
        set_got(g, have);
        if (have == g->bytes) return true;
        bool again = false;
        if (ask(g, have, &again, why)) continue;
        if (!again || stopped(g)) return false;
        failed = size_of(g->part) > have ? 0 : failed + 1u;
        if (failed >= FETCH_ATTEMPTS) {
            char last[WHY];
            memcpy(last, why, WHY);
            says_tried(why, WHY, last, FETCH_ATTEMPTS);
            return false;
        }
        const uint32_t step = failed > FETCH_WAITS ? FETCH_WAITS - 1u : failed ? failed - 1u : 0;
        if (!linger(g, g->wait_ms * fetch_wait_seconds[step] / fetch_wait_seconds[0])) return false;
    }
    return false;
}

static uint8_t *read_whole(const char *path, const uint64_t size)
{
    FILE *f = open_file(path, "rb");
    uint8_t *data = f ? malloc((size_t)size) : NULL;
    if (data && fread(data, 1, (size_t)size, f) != size) {
        free(data);
        data = NULL;
    }
    if (f) fclose(f);
    return data;
}

typedef struct unpacking {
    purr_get *g;
    char folder[PATHS]; // The last made
    char *why;
} unpacking;

static bool put(void *user, const char *name, const uint8_t *data, const uint64_t size, const uint32_t mode)
{
    unpacking *u = user;
    if (stopped(u->g)) return false;
    char to[PATHS];
    const int length = snprintf(to, sizeof to, "%s/%s", u->g->unpacked, name);
    char *cut = strrchr(to, '/');
    if (length >= (int)sizeof to) cut = NULL;
    if (cut) {
        *cut = 0;
        if (strcmp(u->folder, to) != 0) {
            if (!make_folders(to)) {
                says_no_folder(u->why, WHY, to);
                return false;
            }
            memcpy(u->folder, to, strlen(to) + 1u);
        }
        *cut = '/';
    }
    FILE *f = cut ? open_file(to, "wb") : NULL;
    const bool written = f && fwrite(data, 1, (size_t)size, f) == size;
    if (f ? fclose(f) != 0 || !written : true) {
        says_no_write(u->why, WHY, to);
        return false;
    }
    // A program stays one: everything in bin, whatever the archive has for it
    if (strncmp(name, "bin/", 4) == 0) set_mode(to, 0755);
    else if (mode & 0777u) set_mode(to, mode & 0777u);
    return true;
}

static bool unpack(purr_get *g, const uint8_t *zip, const uint64_t size, char *why)
{
    delete_folder(g->unpacked);
    unpacking u = {.g = g, .why = why};
    char broken[1200] = "";
    why[0] = 0;
    switch (purr_unpack(zip, size, put, &u, broken, sizeof broken)) {
    case PURR_UNPACK_DONE: {
        char program[PATHS];
        snprintf(program, sizeof program, "%.*s/bin/" PROGRAM, (int)(PATHS - 32u), g->unpacked);
        if (is_file(program)) return true;
        says_not_purr(why, WHY, g->url, PROGRAM);
        break;
    }
    case PURR_UNPACK_OUTSIDE: says_outside(why, WHY, g->url, broken); break;
    case PURR_UNPACK_BROKEN: says_damaged(why, WHY, g->url, broken); break;
    case PURR_UNPACK_LEFT: break; // Said where it left
    }
    return false;
}

// The unpacked folder becomes purr's in one step. A virus scanner may hold a file of this one for a moment.
static bool place(purr_get *g, char *why)
{
    for (int i = 0; i < FETCH_RENAMES; i++) {
        if (is_file(g->command)) return true;
        delete_folder(g->folder); // Without its purr nothing here made it: one made by hand and left half
        if (rename_folder(g->unpacked, g->folder)) return true;
        if (!linger(g, FETCH_RENAME_WAIT_MS)) return false;
    }
    says_no_rename(why, WHY, g->unpacked, g->folder);
    return false;
}

static bool fetch_whole(purr_get *g, char *why)
{
    // An archive that isn't the one named is fetched once more from its start: what was kept of an earlier fetch may be
    // of another file
    uint8_t *zip = NULL;
    for (int whole = 0; !zip; whole++) {
        if (!download(g, why)) return false;
        zip = read_whole(g->part, g->bytes);
        if (!zip) {
            says_no_read(why, WHY, g->part);
            return false;
        }
        uint8_t digest[32];
        char hash[65];
        purr_sha256_of(zip, (size_t)g->bytes, digest);
        for (int i = 0; i < 32; i++) snprintf(hash + i * 2, 3, "%02x", digest[i]);
        if (strcmp(hash, g->hash) == 0) break;
        free(zip);
        zip = NULL;
        delete_file(g->part);
        set_got(g, 0);
        if (whole) {
            says_wrong_hash(why, WHY, g->url, hash, g->hash);
            return false;
        }
    }
    const bool ok = unpack(g, zip, g->bytes, why) && place(g, why);
    free(zip);
    delete_folder(g->unpacked);
    if (ok) delete_file(g->part);
    return ok;
}

static bool fetch(purr_get *g, char *why)
{
    char parent[PATHS];
    memcpy(parent, g->folder, PATHS);
    *strrchr(parent, '/') = 0;
    if (!make_folders(parent)) {
        says_no_folder(why, WHY, parent);
        return false;
    }
    held lock = HELD_NONE;
    for (int refused = 0;;) {
        const int ours = hold(g->lock, &lock);
        if (ours > 0) break;
        // One that's being deleted is refused for a moment
        refused = ours < 0 ? refused + 1 : 0;
        if (refused >= FETCH_LOCK_TRIES) {
            says_no_write(why, WHY, g->lock);
            return false;
        }
        // Another program fetches it: how far that is, is how far this is
        set_got(g, size_of(g->part));
        if (!linger(g, FETCH_LOCK_WAIT_MS)) return false;
    }
    const bool ok = is_file(g->command) || fetch_whole(g, why);
    let_go(lock);
    return ok;
}

static void run(purr_get *g)
{
    char why[WHY] = "";
    bool ok = fetch(g, why);
    enter();
    while (!ok && g->over) {
        g->over = g->stops = false;
        leave();
        ok = fetch(g, why);
        enter();
    }
    if (ok) g->phase = PURR_GET_READY;
    else if (g->stops) g->phase = PURR_GET_IDLE;
    else {
        says_failed(g->words, sizeof g->words, g->engine, g->version, why, g->url, g->folder);
        g->phase = PURR_GET_FAILED;
    }
    g->running = false;
    const bool last = g->nobodys;
    leave();
    if (last) free(g);
}

// The thread keeps the library it runs in: the engine may let go of that while a name is looked up, which nothing ends.
static const char anchor = 0;
#ifdef _WIN32
static DWORD WINAPI thread(void *g)
{
    HMODULE own = NULL;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (const wchar_t *)(const void *)&anchor, &own);
    run(g);
    if (own) FreeLibraryAndExitThread(own, 0);
    return 0;
}
#else
static void *thread(void *g)
{
    run(g);
    return NULL;
}
#endif

static bool start(purr_get *g)
{
#ifdef _WIN32
    const HANDLE t = CreateThread(NULL, 0, thread, g, 0, NULL);
    if (t) CloseHandle(t);
    return t != NULL;
#else
    Dl_info own;
    if (dladdr(&anchor, &own) && own.dli_fname) dlopen(own.dli_fname, RTLD_NOW); // Kept from here on
    pthread_t t;
    const bool ok = pthread_create(&t, NULL, thread, g) == 0;
    if (ok) pthread_detach(t);
    return ok;
#endif
}

void purr_get_begin(purr_get *g)
{
    enter();
    const bool wanted = g->phase == PURR_GET_IDLE || g->phase == PURR_GET_FAILED, ending = g->running;
    if (wanted) {
        g->got = 0;
        g->words[0] = 0;
        g->phase = is_file(g->command) ? PURR_GET_READY : PURR_GET_FETCHING;
        if (g->phase == PURR_GET_FETCHING) {
            if (ending) g->over = true; // Stopped, and still at a name's lookup: it begins again after that
            else g->stops = false;
            g->running = true;
        }
    }
    const bool begins = wanted && !ending && g->running;
    leave();
    if (!begins || start(g)) return;
    enter();
    g->running = false;
    g->phase = PURR_GET_FAILED;
    says_failed(g->words, sizeof g->words, g->engine, g->version, "the system has no thread for it", g->url, g->folder);
    leave();
}

void purr_get_stop(purr_get *g)
{
    enter();
    g->stops = true;
    g->over = false;
    leave();
    const double ends = rtc_now() + 1.0; // Only a name's lookup takes longer than that
    for (;;) {
        const bool late = rtc_now() >= ends;
        enter();
        const bool running = g->running;
        if ((!running || late) && g->phase == PURR_GET_FETCHING) g->phase = PURR_GET_IDLE;
        leave();
        if (!running || late) return;
        rest(5);
    }
}

void purr_get_free(purr_get *g)
{
    if (!g) return;
    purr_get_stop(g);
    enter();
    const bool running = g->running;
    g->nobodys = running;
    leave();
    if (!running) free(g);
}

void purr_get_read(purr_get *g, purr_get_state *out)
{
    enter();
    out->phase = g->phase;
    out->got = g->got;
    out->bytes = g->bytes;
    memcpy(out->words, g->words, sizeof out->words);
    leave();
}
