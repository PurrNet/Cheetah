#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE // pipe2
#endif
#ifndef _WIN32
#define _DEFAULT_SOURCE // realpath, readlink, lstat under strict C
#endif

#include "sys.h"

#include <stdio.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <windows.h>
#include <wchar.h>
#else
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

#include "file_version.h"
#include "purr/internal/held_file.h"

static char *copy(const char *s)
{
    const size_t n = strlen(s);
    char *out = malloc(n + 1);
    if (!out) abort();
    memcpy(out, s, n + 1);
    return out;
}

static void to_forward_slashes(char *s)
{
    for (; *s; s++) {
        if (*s == '\\') *s = '/';
    }
}

char *path_join(const char *a, const char *b)
{
    const size_t na = strlen(a);
    const bool slash = na > 0 && a[na - 1] != '/' && a[na - 1] != '\\';
    char *out = malloc(na + strlen(b) + 2);
    if (!out) abort();
    snprintf(out, na + strlen(b) + 2, "%s%s%s", a, slash ? "/" : "", b);
    return out;
}

char *path_dir(const char *path)
{
    char *out = copy(path);
    to_forward_slashes(out);
    char *slash = strrchr(out, '/');
    if (slash) *slash = '\0';
    else strcpy(out, ".");
    return out;
}

const char *path_base(const char *path)
{
    const char *base = path;
    for (const char *p = path; *p; p++) {
        if (*p == '/' || *p == '\\') base = p + 1;
    }
    return base;
}

#ifndef _WIN32
// The whole path of what isn't there, as a file a run is about to write isn't:
// realpath answers only for what exists. So it's asked for as much of the path
// as is there, a name less at a time from the end, down to the current folder
// for a path that isn't from the root, and the names left follow as they were
// typed: a file has the path it will have once it's written. NULL for no path
// at all, and when nothing answers (the current folder is gone).
static char *absolute_missing(const char *path)
{
    size_t end = strlen(path);
    while (end > 1 && path[end - 1] == '/') end--;
    if (end == 0) return NULL;
    char *typed = copy(path); // Without the slashes at its end
    typed[end] = '\0';
    char *head = copy(typed); // Room for "." too, which a path of one character has
    char *out = NULL;
    for (size_t at = end; !out;) {
        while (at > 0 && typed[at - 1] != '/') at--; // Before a name that isn't there
        const size_t rest = at;
        while (at > 1 && typed[at - 1] == '/') at--;
        const size_t n = at > 0 ? at : 1; // With nothing before the name, the current folder
        memcpy(head, at > 0 ? typed : ".", n);
        head[n] = '\0';
        char *resolved = realpath(head, NULL);
        if (resolved) out = path_join(resolved, typed + rest);
        free(resolved);
        if (at == 0 || (at == 1 && typed[0] == '/')) break; // The current folder was the last to ask, or the root
    }
    free(head);
    free(typed);
    return out;
}
#endif

char *path_absolute(const char *path)
{
#ifdef _WIN32
    char buffer[MAX_PATH * 4];
    const DWORD n = GetFullPathNameA(path, sizeof buffer, buffer, NULL);
    char *out = copy(n > 0 && n < sizeof buffer ? buffer : path);
#else
    char *resolved = realpath(path, NULL);
    if (!resolved) resolved = absolute_missing(path);
    char *out = resolved ? resolved : copy(path);
#endif
    to_forward_slashes(out);
    const size_t n2 = strlen(out);
    if (n2 > 1 && out[n2 - 1] == '/') out[n2 - 1] = '\0';
    return out;
}

char *sys_exe_path(void)
{
    char buffer[4096] = "";
#ifdef _WIN32
    GetModuleFileNameA(NULL, buffer, sizeof buffer);
#elif defined(__APPLE__)
    uint32_t size = sizeof buffer;
    _NSGetExecutablePath(buffer, &size);
#else
    const ssize_t n = readlink("/proc/self/exe", buffer, sizeof buffer - 1);
    if (n > 0) buffer[n] = '\0';
#endif
    return path_absolute(buffer);
}

char *sys_exe_dir(void)
{
    char *absolute = sys_exe_path();
    char *dir = path_dir(absolute);
    free(absolute);
    return dir;
}

bool sys_exists(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0;
}

bool sys_is_dir(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0 && (info.st_mode & S_IFMT) == S_IFDIR;
}

int64_t sys_mtime(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0 ? (int64_t)info.st_mtime : 0;
}

uint64_t sys_stamp_of(const uint64_t version, const uint64_t size)
{
    return (version ^ size * 0xD6E8FEB86659FD93ull) | 1u;
}

uint64_t sys_file_stamp(const char *path)
{
#ifdef _WIN32
    const HANDLE file = CreateFileA(path, FILE_READ_ATTRIBUTES, FILE_VERSION_SHARE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (file == INVALID_HANDLE_VALUE) return 0;
    unsigned long long size = 0, version = 0;
    bool is_folder;
    const bool told = file_version_ask(file, &size, &version, &is_folder);
    CloseHandle(file);
    return told ? sys_stamp_of(version, size) : 0;
#else
    struct stat info;
    return stat(path, &info) == 0 ? sys_stamp_of(file_version_of_stat(&info), (uint64_t)info.st_size) : 0;
#endif
}

uint64_t sys_file_written(const char *path)
{
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA info;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &info)) return 0;
    return (uint64_t)info.ftLastWriteTime.dwHighDateTime << 32 | info.ftLastWriteTime.dwLowDateTime;
#else
    struct stat info;
    if (stat(path, &info) != 0) return 0;
#ifdef __APPLE__
    return (uint64_t)info.st_mtimespec.tv_sec * 1000000000u + (uint64_t)info.st_mtimespec.tv_nsec;
#else
    return (uint64_t)info.st_mtim.tv_sec * 1000000000u + (uint64_t)info.st_mtim.tv_nsec;
#endif
#endif
}

uint64_t sys_time(void)
{
#ifdef _WIN32
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    return (uint64_t)now.dwHighDateTime << 32 | now.dwLowDateTime;
#else
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    return (uint64_t)now.tv_sec * 1000000000u + (uint64_t)now.tv_nsec;
#endif
}

int64_t sys_file_size(const char *path)
{
#ifdef _WIN32
    // The file's own record, which is current while it's written, unlike
    // what a directory listing sees.
    WIN32_FILE_ATTRIBUTE_DATA info;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &info)) return -1;
    return (int64_t)((uint64_t)info.nFileSizeHigh << 32 | info.nFileSizeLow);
#else
    struct stat info;
    return stat(path, &info) == 0 ? (int64_t)info.st_size : -1;
#endif
}

static bool make_dir(const char *path)
{
#ifdef _WIN32
    return _mkdir(path) == 0;
#else
    return mkdir(path, 0777) == 0;
#endif
}

bool sys_mkdirs(const char *path)
{
    char *p = copy(path);
    to_forward_slashes(p);
    for (char *c = p + 1; *c; c++) {
        if (*c != '/') continue;
        *c = '\0';
        if (!sys_exists(p)) make_dir(p);
        *c = '/';
    }
    if (!sys_exists(p)) make_dir(p);
    const bool ok = sys_is_dir(p);
    free(p);
    return ok;
}

void sys_hide(const char *path)
{
#ifdef _WIN32
    const DWORD attributes = GetFileAttributesA(path);
    if (attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_HIDDEN)) {
        SetFileAttributesA(path, attributes | FILE_ATTRIBUTE_HIDDEN);
    }
#else
    (void)path;
#endif
}

bool sys_enter(const char *folder)
{
#ifdef _WIN32
    return SetCurrentDirectoryA(folder) != 0;
#else
    return chdir(folder) == 0;
#endif
}

bool sys_rename(const char *from, const char *to)
{
#ifdef _WIN32
    return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING) != 0;
#else
    return rename(from, to) == 0;
#endif
}

bool sys_rename_held(const char *from, const char *to, const int wait_ms)
{
#ifdef _WIN32
    ULONGLONG since = 0;
    while (MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING) == 0) {
        if (!purr_held_again(to, NULL, GetLastError(), &since, (DWORD)wait_ms)) return false;
    }
    return true;
#else
    (void)wait_ms;
    return rename(from, to) == 0;
#endif
}

bool sys_replace(const char *from, const char *to)
{
#ifdef _WIN32
    return sys_rename_held(from, to, PURR_HELD_MOST);
#else
    return sys_rename(from, to);
#endif
}

bool sys_remove(const char *path)
{
#ifdef _WIN32
    if (sys_is_dir(path)) return RemoveDirectoryA(path) != 0;
    SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL);
    return DeleteFileA(path) != 0;
#else
    return remove(path) == 0;
#endif
}

typedef struct tree_walk {
    const char *dir;
    bool ok;
} tree_walk;

static void remove_entry(void *user, const char *name, const bool is_dir)
{
    tree_walk *w = user;
    char *path = path_join(w->dir, name);
    if (is_dir) w->ok &= sys_remove_tree(path);
    else w->ok &= sys_remove(path);
    free(path);
}

bool sys_remove_tree(const char *path)
{
    if (!sys_exists(path)) return true;
    if (!sys_is_dir(path)) return sys_remove(path);
    tree_walk w = {path, true};
    sys_list(path, remove_entry, &w);
    return sys_remove(path) && w.ok;
}

char *sys_read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = malloc((size_t)(size > 0 ? size : 0) + 1);
    if (!text) abort();
    const size_t n = fread(text, 1, (size_t)(size > 0 ? size : 0), f);
    fclose(f);
    text[n] = '\0';
    if (len) *len = n;
    return text;
}

bool sys_write_file(const char *path, const char *data, const size_t len)
{
    FILE *f = fopen(path, "wb");
#ifdef _WIN32
    ULONGLONG since = 0;
    while (!f && purr_held_again(path, NULL, _doserrno, &since, PURR_HELD_MOST)) f = fopen(path, "wb");
#endif
    if (!f) return false;
    const bool ok = fwrite(data, 1, len, f) == len;
    return fclose(f) == 0 && ok;
}

bool sys_write_text(const char *path, const char *text)
{
    return sys_write_file(path, text, strlen(text));
}

bool sys_copy_file(const char *from, const char *to)
{
#ifdef _WIN32
    ULONGLONG since = 0;
    while (CopyFileA(from, to, FALSE) == 0) { // The system's own copy: a third of the time of reading it and writing it
        if (!purr_held_again(to, NULL, GetLastError(), &since, PURR_HELD_MOST)) return false;
    }
    return true;
#else
    FILE *in = fopen(from, "rb");
    if (!in) return false;
    FILE *out = fopen(to, "wb");
    enum { CHUNK = 4 << 20 };
    char *bytes = out ? malloc(CHUNK) : NULL;
    bool ok = bytes != NULL;
    for (size_t n; ok && (n = fread(bytes, 1, CHUNK, in)) != 0;) ok = fwrite(bytes, 1, n, out) == n;
    ok = ok && !ferror(in);
    free(bytes);
    fclose(in);
    if (out && fclose(out) != 0) ok = false;
    return ok;
#endif
}

void sys_list(const char *dir, const sys_entry_fn found, void *user)
{
#ifdef _WIN32
    char *pattern = path_join(dir, "*");
    WIN32_FIND_DATAA entry;
    const HANDLE search = FindFirstFileExA(pattern, FindExInfoBasic, &entry, FindExSearchNameMatch, NULL,
                                           FIND_FIRST_EX_LARGE_FETCH);
    free(pattern);
    if (search == INVALID_HANDLE_VALUE) return;
    do {
        if (strcmp(entry.cFileName, ".") == 0 || strcmp(entry.cFileName, "..") == 0) continue;
        const bool is_dir = (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0
                         && (entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0;
        found(user, entry.cFileName, is_dir);
    } while (FindNextFileA(search, &entry));
    FindClose(search);
#else
    DIR *d = opendir(dir);
    if (!d) return;
    for (const struct dirent *entry; (entry = readdir(d));) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
        char *path = path_join(dir, entry->d_name);
        struct stat info;
        found(user, entry->d_name, lstat(path, &info) == 0 && S_ISDIR(info.st_mode));
        free(path);
    }
    closedir(d);
#endif
}

const char *sys_env(const char *name)
{
    const char *value = getenv(name);
    return value && value[0] ? value : NULL;
}

void sys_set_env(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

void sys_close_inherited(void)
{
#ifndef _WIN32
    for (int fd = 3; fd < 1024; fd++) close(fd);
#endif
}

void sys_unset_env(const char *name)
{
#ifdef _WIN32
    _putenv_s(name, "");
    SetEnvironmentVariableA(name, NULL);
#else
    unsetenv(name);
#endif
}

bool sys_redirect_output(const char *path)
{
    fflush(stdout);
    fflush(stderr);
#ifdef _WIN32
    int fd = -1;
    if (_sopen_s(&fd, path, _O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY, _SH_DENYNO, _S_IREAD | _S_IWRITE) != 0 || fd < 0)
        return false;
    const bool ok = _dup2(fd, 1) == 0 && _dup2(fd, 2) == 0;
    _close(fd);
    if (!ok) return false;
    SetStdHandle(STD_OUTPUT_HANDLE, (HANDLE)_get_osfhandle(1));
    SetStdHandle(STD_ERROR_HANDLE, (HANDLE)_get_osfhandle(2));
    return true;
#else
    const int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return false;
    const bool ok = dup2(fd, 1) >= 0 && dup2(fd, 2) >= 0;
    close(fd);
    return ok;
#endif
}

bool sys_hidden(void)
{
    const char *value = sys_env("PURR_HIDDEN");
    const bool hidden = value && strcmp(value, "0") != 0;
#ifdef _WIN32
    // What purr starts shows none of the system's dialogs either (a library a
    // game needs that's missing, a crash): they take purr's own setting
    if (hidden) SetErrorMode(GetErrorMode() | SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
#endif
    return hidden;
}

const char *sys_tool(const char *name)
{
#ifdef _WIN32
    const char *windows = sys_env("SystemRoot");
    if (windows) {
        char file[64];
        snprintf(file, sizeof file, "System32/%s.exe", name);
        char *path = path_join(windows, file);
        if (sys_exists(path)) return path;
        free(path);
    }
#endif
    return name; // Found on PATH
}

int64_t sys_now_ms(void)
{
#ifdef _WIN32
    return (int64_t)GetTickCount64();
#else
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
#endif
}

static void (*heard_by)(const char *said); // sys_set_heard's

void sys_set_heard(void (*heard)(const char *said))
{
    heard_by = heard;
}

static int run_heard(const char *const *argv)
{
    sys_process *p = sys_start_kept(argv);
    if (!p) return -1;
    int code = -1;
    char *said = NULL;
    if (sys_wait_any(&p, 1, &code, &said) < 0) {
        sys_kill(p);
        return -1;
    }
    if (said && *said) heard_by(said);
    free(said);
    return code;
}

bool sys_is_terminal(void)
{
#ifdef _WIN32
    DWORD mode;
    return GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode) != 0;
#else
    return isatty(STDOUT_FILENO) != 0;
#endif
}

struct sys_activity {
    void (*draw)(void *user, bool done);
    void *user;
    atomic_bool stopped;
    FILE *log;
    int saved;
#ifdef _WIN32
    HANDLE thread;
    HANDLE wake;
#else
    pthread_t thread;
    pthread_mutex_t mutex;
    pthread_cond_t wake;
#endif
};

#ifdef _WIN32
#define activity_dup _dup
#define activity_dup2 _dup2
#define activity_fileno _fileno
#define activity_close _close
static DWORD WINAPI activity_draw(void *user)
#else
#define activity_dup dup
#define activity_dup2 dup2
#define activity_fileno fileno
#define activity_close close
static void *activity_draw(void *user)
#endif
{
    sys_activity *activity = user;
    while (!atomic_load_explicit(&activity->stopped, memory_order_acquire)) {
        activity->draw(activity->user, false);
#ifdef _WIN32
        if (WaitForSingleObject(activity->wake, 100) != WAIT_TIMEOUT) break;
#else
        pthread_mutex_lock(&activity->mutex);
        if (!atomic_load_explicit(&activity->stopped, memory_order_acquire)) {
            struct timespec until;
            clock_gettime(CLOCK_REALTIME, &until);
            until.tv_nsec += 100000000;
            if (until.tv_nsec >= 1000000000) { until.tv_sec++; until.tv_nsec -= 1000000000; }
            pthread_cond_timedwait(&activity->wake, &activity->mutex, &until);
        }
        pthread_mutex_unlock(&activity->mutex);
#endif
    }
    return 0;
}

static int activity_stderr(const int fd)
{
    const int result = activity_dup2(fd, activity_fileno(stderr));
#ifdef _WIN32
    // CreateProcess uses the Win32 handle, while compiler diagnostics use the CRT.
    if (result >= 0) {
        HANDLE handle = (HANDLE)_get_osfhandle(activity_fileno(stderr));
        SetHandleInformation(handle, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
        SetStdHandle(STD_ERROR_HANDLE, handle);
    }
#endif
    return result;
}

sys_activity *sys_activity_begin(void (*draw)(void *user, bool done), void *user)
{
    sys_activity *activity = calloc(1, sizeof *activity);
    if (!activity) return NULL;
    activity->saved = -1;
    activity->log = tmpfile();
    if (!activity->log) { free(activity); return NULL; }
    fflush(stderr);
    activity->saved = activity_dup(activity_fileno(stderr));
    if (activity->saved < 0 || activity_stderr(activity_fileno(activity->log)) < 0) {
        if (activity->saved >= 0) activity_close(activity->saved);
        fclose(activity->log);
        free(activity);
        return NULL;
    }
    activity->draw = draw;
    activity->user = user;
    atomic_init(&activity->stopped, false);
#ifdef _WIN32
    activity->wake = CreateEventA(NULL, TRUE, FALSE, NULL);
    if (activity->wake) activity->thread = CreateThread(NULL, 0, activity_draw, activity, 0, NULL);
    const bool started = activity->thread != NULL;
#else
    const bool mutex_ready = pthread_mutex_init(&activity->mutex, NULL) == 0;
    const bool wake_ready = mutex_ready && pthread_cond_init(&activity->wake, NULL) == 0;
    const bool started = wake_ready && pthread_create(&activity->thread, NULL, activity_draw, activity) == 0;
#endif
    if (started) return activity;
#ifdef _WIN32
    if (activity->wake) CloseHandle(activity->wake);
#else
    if (wake_ready) pthread_cond_destroy(&activity->wake);
    if (mutex_ready) pthread_mutex_destroy(&activity->mutex);
#endif
    activity_stderr(activity->saved);
    activity_close(activity->saved);
    fclose(activity->log);
    free(activity);
    return NULL;
}

void sys_activity_end(sys_activity *activity)
{
    if (!activity) return;
#ifdef _WIN32
    atomic_store_explicit(&activity->stopped, true, memory_order_release);
    SetEvent(activity->wake);
    WaitForSingleObject(activity->thread, INFINITE);
    CloseHandle(activity->thread);
    CloseHandle(activity->wake);
#else
    pthread_mutex_lock(&activity->mutex);
    atomic_store_explicit(&activity->stopped, true, memory_order_release);
    pthread_cond_signal(&activity->wake);
    pthread_mutex_unlock(&activity->mutex);
    pthread_join(activity->thread, NULL);
    pthread_cond_destroy(&activity->wake);
    pthread_mutex_destroy(&activity->mutex);
#endif
    activity->draw(activity->user, true);
    fflush(stderr);
    activity_stderr(activity->saved);
    activity_close(activity->saved);
    rewind(activity->log);
    char bytes[4096];
    size_t count;
    while ((count = fread(bytes, 1, sizeof bytes, activity->log)) != 0) fwrite(bytes, 1, count, stderr);
    fflush(stderr);
    fclose(activity->log);
    free(activity);
}

// ---------------------------------------------------------------------------
// Programs

#ifdef _WIN32

// One argument as the program's CommandLineToArgvW will read it back.
static void append_arg(char **out, size_t *len, size_t *cap, const char *arg)
{
#define PUT(c)                                                                                                   \
    do {                                                                                                         \
        if (*len + 2 >= *cap) {                                                                                  \
            *cap = *cap * 2 + 64;                                                                                \
            *out = realloc(*out, *cap);                                                                          \
            if (!*out) abort();                                                                                  \
        }                                                                                                        \
        (*out)[(*len)++] = (c);                                                                                  \
    } while (0)
    if (*len > 0) PUT(' ');
    if (arg[0] && !strpbrk(arg, " \t\n\v\"")) {
        for (const char *p = arg; *p; p++) PUT(*p);
        (*out)[*len] = '\0';
        return;
    }
    PUT('"');
    for (const char *p = arg;; p++) {
        int slashes = 0;
        while (*p == '\\') {
            slashes++;
            p++;
        }
        if (*p == '\0') {
            for (int i = 0; i < slashes * 2; i++) PUT('\\');
            break;
        }
        if (*p == '"') {
            for (int i = 0; i < slashes * 2 + 1; i++) PUT('\\');
        } else {
            for (int i = 0; i < slashes; i++) PUT('\\');
        }
        PUT(*p);
    }
    PUT('"');
    (*out)[*len] = '\0';
#undef PUT
}

static bool ends_with(const char *s, const char *suffix)
{
    const size_t n = strlen(s);
    const size_t k = strlen(suffix);
    return n >= k && _stricmp(s + n - k, suffix) == 0;
}

// Only start_process and capture expose inheritable handles to sibling spawns.
static SRWLOCK spawn_lock = SRWLOCK_INIT;

static atomic_uint_fast64_t kept_temp_seq;

// Opens a temporary, auto-deleting file for a kept child's combined stdout+stderr.
// Reading a regular file after the child exits never blocks on an unrelated child
// that might have inherited the handle while CreateProcess ran concurrently.
static HANDLE open_kept_file(void)
{
    wchar_t dir[MAX_PATH * 4];
    const DWORD n = GetTempPathW((DWORD)_countof(dir), dir);
    if (!n || n >= _countof(dir)) return INVALID_HANDLE_VALUE;
    const DWORD pid = GetCurrentProcessId();
    for (int attempt = 0; attempt < 64; attempt++) {
        const uint64_t seq = atomic_fetch_add_explicit(&kept_temp_seq, 1, memory_order_relaxed);
        wchar_t path[MAX_PATH * 4 + 64];
        swprintf(path, _countof(path), L"%lspurr-out-%lu-%llu.tmp", dir, (unsigned long)pid, (unsigned long long)seq);
        const HANDLE h = CreateFileW(path, GENERIC_READ | GENERIC_WRITE,
                                     FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, CREATE_NEW,
                                     FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
        if (h != INVALID_HANDLE_VALUE) return h;
        if (GetLastError() != ERROR_FILE_EXISTS) return INVALID_HANDLE_VALUE;
    }
    return INVALID_HANDLE_VALUE;
}

static char *read_kept_file(HANDLE h)
{
    LARGE_INTEGER zero = {0};
    SetFilePointerEx(h, zero, NULL, FILE_BEGIN);
    size_t len = 0, cap = 8192;
    char *text = malloc(cap);
    if (!text) abort();
    for (;;) {
        if (len + 4096 + 1 > cap) {
            cap = cap * 2 + 8192;
            text = realloc(text, cap);
            if (!text) abort();
        }
        DWORD got = 0;
        if (!ReadFile(h, text + len, 4096, &got, NULL) || got == 0) break;
        len += got;
    }
    text[len] = '\0';
    CloseHandle(h);
    return text;
}

// What the program prints and its errors go nowhere with `quiet`, into a temp file
// whose handle `kept` is given when that's asked for, and otherwise where
// purr's own do. `held`: it runs once its thread is let go on (ResumeThread).
static bool start_process(const char *const *argv, const char *cwd, const bool quiet, const bool held, HANDLE *kept,
                          PROCESS_INFORMATION *process)
{
    char *line = NULL;
    size_t len = 0;
    size_t cap = 0;
    for (int i = 0; argv[i]; i++) append_arg(&line, &len, &cap, argv[i]);

    // Batch files run through cmd.
    char *command = line;
    if (ends_with(argv[0], ".bat") || ends_with(argv[0], ".cmd")) {
        command = malloc(len + 32);
        if (!command) abort();
        snprintf(command, len + 32, "cmd.exe /d /s /c \"%s\"", line);
    }

    STARTUPINFOEXA startup;
    memset(&startup, 0, sizeof startup);
    startup.StartupInfo.cb = sizeof startup.StartupInfo;
    HANDLE input = INVALID_HANDLE_VALUE;
    HANDLE output = INVALID_HANDLE_VALUE;
    HANDLE kept_file = INVALID_HANDLE_VALUE;
    LPPROC_THREAD_ATTRIBUTE_LIST attr_list = NULL;
    HANDLE inherit_list[2]; // UpdateProcThreadAttribute borrows this through CreateProcess.
    const bool redirected = quiet || kept;
    DWORD flags = (redirected || sys_hidden() ? CREATE_NO_WINDOW : 0u) | (held ? CREATE_SUSPENDED : 0u);
    if (kept) {
        kept_file = open_kept_file();
        if (kept_file == INVALID_HANDLE_VALUE) {
            if (command != line) free(command);
            free(line);
            return false;
        }
    }
    // Serialize inheritable handle creation + CreateProcess so concurrent spawns cannot leak handles.
    AcquireSRWLockExclusive(&spawn_lock);
    if (redirected) {
        SECURITY_ATTRIBUTES inherit = {sizeof inherit, NULL, TRUE};
        if (kept) {
            const HANDLE self = GetCurrentProcess();
            if (!DuplicateHandle(self, kept_file, self, &output, 0, TRUE, DUPLICATE_SAME_ACCESS)) {
                ReleaseSRWLockExclusive(&spawn_lock);
                CloseHandle(kept_file);
                if (command != line) free(command);
                free(line);
                return false;
            }
            input = CreateFileA("NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, NULL);
            if (input == INVALID_HANDLE_VALUE) {
                CloseHandle(output);
                ReleaseSRWLockExclusive(&spawn_lock);
                CloseHandle(kept_file);
                if (command != line) free(command);
                free(line);
                return false;
            }
            // Explicitly restrict inherited handles to input+output so this compiler cannot inherit
            // pipes owned by concurrent spawns (such as curl asset fetches on the main thread).
            SIZE_T attr_size = 0;
            InitializeProcThreadAttributeList(NULL, 1, 0, &attr_size);
            if (attr_size > 0) {
                attr_list = malloc(attr_size);
                if (attr_list && InitializeProcThreadAttributeList(attr_list, 1, 0, &attr_size)) {
                    inherit_list[0] = input;
                    inherit_list[1] = output;
                    if (UpdateProcThreadAttribute(attr_list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                                  inherit_list, sizeof inherit_list, NULL, NULL)) {
                        startup.StartupInfo.cb = sizeof startup;
                        startup.lpAttributeList = attr_list;
                        flags |= EXTENDED_STARTUPINFO_PRESENT;
                    } else {
                        DeleteProcThreadAttributeList(attr_list);
                        free(attr_list);
                        attr_list = NULL;
                    }
                } else {
                    free(attr_list);
                    attr_list = NULL;
                }
            }
            startup.StartupInfo.hStdInput = input;
        } else {
            output = CreateFileA("NUL", GENERIC_WRITE, FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, NULL);
            if (output == INVALID_HANDLE_VALUE) {
                ReleaseSRWLockExclusive(&spawn_lock);
                if (command != line) free(command);
                free(line);
                return false;
            }
            startup.StartupInfo.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        }
        startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        startup.StartupInfo.hStdOutput = output;
        startup.StartupInfo.hStdError = output;
    } else {
        // The program gets the caller's handles as they are, a pipe's or a
        // file's too, so what a run says reaches whoever reads purr's.
        startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        startup.StartupInfo.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        startup.StartupInfo.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
        startup.StartupInfo.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    }
    BOOL started = CreateProcessA(NULL, command, NULL, NULL, TRUE, flags, NULL, cwd, &startup.StartupInfo, process);
    if (output != INVALID_HANDLE_VALUE) CloseHandle(output);
    if (input != INVALID_HANDLE_VALUE) CloseHandle(input);
    ReleaseSRWLockExclusive(&spawn_lock);
    if (attr_list) {
        DeleteProcThreadAttributeList(attr_list);
        free(attr_list);
    }
    if (command != line) free(command);
    free(line);
    if (!started) {
        if (kept_file != INVALID_HANDLE_VALUE) CloseHandle(kept_file);
        return false;
    }
    if (kept) *kept = kept_file;
    return true;
}

int sys_run(const char *const *argv, const char *cwd, const bool quiet)
{
    if (heard_by && !quiet && !cwd) return run_heard(argv);
    PROCESS_INFORMATION process;
    if (!start_process(argv, cwd, quiet, false, NULL, &process)) return -1;
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
    return (int)code;
}

struct sys_process {
    PROCESS_INFORMATION info;
    // For a program whose words are kept (sys_start_kept): handle to its auto-deleting output file.
    HANDLE said;
    // What it and all it starts are in (sys_start_family), and end with: NULL for one alone
    HANDLE family;
};

sys_process *sys_start(const char *const *argv, const char *cwd)
{
    sys_process *p = calloc(1, sizeof *p);
    if (!p) abort();
    p->said = INVALID_HANDLE_VALUE;
    if (!start_process(argv, cwd, false, false, NULL, &p->info)) {
        free(p);
        return NULL;
    }
    return p;
}

sys_process *sys_start_kept(const char *const *argv)
{
    sys_process *p = calloc(1, sizeof *p);
    if (!p) abort();
    p->said = INVALID_HANDLE_VALUE;
    if (!start_process(argv, NULL, false, false, &p->said, &p->info)) {
        free(p);
        return NULL;
    }
    return p;
}

sys_process *sys_start_family(const char *const *argv)
{
    sys_process *p = calloc(1, sizeof *p);
    if (!p) abort();
    p->said = INVALID_HANDLE_VALUE;
    p->family = CreateJobObjectA(NULL, NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;
    memset(&limits, 0, sizeof limits);
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!p->family || !SetInformationJobObject(p->family, JobObjectExtendedLimitInformation, &limits, sizeof limits)
        || !start_process(argv, NULL, false, true, &p->said, &p->info)) {
        if (p->family) CloseHandle(p->family);
        free(p);
        return NULL;
    }
    const bool in = AssignProcessToJobObject(p->family, p->info.hProcess);
    if (in && ResumeThread(p->info.hThread) != (DWORD)-1) return p;
    sys_kill(p);
    return NULL;
}

int sys_wait_any_timeout(sys_process *const *processes, const int count, const int timeout_ms, int *code, char **said)
{
    HANDLE handles[SYS_AT_ONCE];
    if (count < 1 || count > SYS_AT_ONCE) return -1;
    for (int i = 0; i < count; i++) handles[i] = processes[i]->info.hProcess;
    const DWORD wait = timeout_ms < 0 ? INFINITE : (DWORD)timeout_ms;
    const DWORD ended = WaitForMultipleObjects((DWORD)count, handles, FALSE, wait);
    if (ended == WAIT_TIMEOUT) return -2;
    if (ended >= WAIT_OBJECT_0 + (DWORD)count) return -1;
    const int which = (int)(ended - WAIT_OBJECT_0);
    sys_process *p = processes[which];
    DWORD exit_code = 1;
    GetExitCodeProcess(p->info.hProcess, &exit_code);
    CloseHandle(p->info.hProcess);
    CloseHandle(p->info.hThread);
    if (p->family) CloseHandle(p->family);
    *code = (int)exit_code;
    *said = p->said != INVALID_HANDLE_VALUE ? read_kept_file(p->said) : NULL;
    free(p);
    return which;
}

int sys_wait_any(sys_process *const *processes, const int count, int *code, char **said)
{
    return sys_wait_any_timeout(processes, count, -1, code, said);
}

int sys_processors(void)
{
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    return info.dwNumberOfProcessors > 0 ? (int)info.dwNumberOfProcessors : 1;
}

bool sys_wait(sys_process *p, const int ms, int *code)
{
    if (WaitForSingleObject(p->info.hProcess, (DWORD)ms) != WAIT_OBJECT_0) return false;
    DWORD exit_code = 1;
    GetExitCodeProcess(p->info.hProcess, &exit_code);
    CloseHandle(p->info.hProcess);
    CloseHandle(p->info.hThread);
    free(p);
    *code = (int)exit_code;
    return true;
}

void sys_kill(sys_process *p)
{
    if (p->family) TerminateJobObject(p->family, 1);
    TerminateProcess(p->info.hProcess, 1);
    WaitForSingleObject(p->info.hProcess, INFINITE);
    CloseHandle(p->info.hProcess);
    CloseHandle(p->info.hThread);
    if (p->family) CloseHandle(p->family);
    if (p->said != INVALID_HANDLE_VALUE) CloseHandle(p->said);
    free(p);
}

// What a program prints into `out`, with its errors too when `errors`. `fed` is all it reads from its input, NULL for
// purr's own.
static int capture(const char *const *argv, const char *cwd, const char *fed, char *out, const size_t size, const bool errors)
{
    char *line = NULL;
    size_t len = 0;
    size_t cap = 0;
    for (int i = 0; argv[i]; i++) append_arg(&line, &len, &cap, argv[i]);
    SECURITY_ATTRIBUTES inherit = {sizeof inherit, NULL, TRUE};
    HANDLE read_end, write_end;
    AcquireSRWLockExclusive(&spawn_lock);
    if (!CreatePipe(&read_end, &write_end, &inherit, 0)) {
        ReleaseSRWLockExclusive(&spawn_lock);
        free(line);
        return -1;
    }
    SetHandleInformation(read_end, HANDLE_FLAG_INHERIT, 0);
    // Its own end of `fed` stays with purr, so the program's input ends once purr has written it
    HANDLE fed_read = NULL, fed_write = NULL;
    if (fed) {
        if (!CreatePipe(&fed_read, &fed_write, &inherit, (DWORD)strlen(fed) + 1)) {
            ReleaseSRWLockExclusive(&spawn_lock);
            CloseHandle(read_end);
            CloseHandle(write_end);
            free(line);
            return -1;
        }
        SetHandleInformation(fed_write, HANDLE_FLAG_INHERIT, 0);
    }
    const HANDLE null_file = CreateFileA("NUL", GENERIC_WRITE, FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, NULL);
    STARTUPINFOA startup;
    memset(&startup, 0, sizeof startup);
    startup.cb = sizeof startup;
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = fed ? fed_read : GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput = write_end;
    startup.hStdError = errors ? write_end : null_file;
    PROCESS_INFORMATION process;
    const BOOL started = CreateProcessA(NULL, line, NULL, NULL, TRUE, 0, NULL, cwd, &startup, &process);
    CloseHandle(write_end);
    if (fed) CloseHandle(fed_read);
    if (null_file != INVALID_HANDLE_VALUE) CloseHandle(null_file);
    ReleaseSRWLockExclusive(&spawn_lock);
    free(line);
    if (fed) {
        DWORD wrote = 0;
        if (started) WriteFile(fed_write, fed, (DWORD)strlen(fed), &wrote, NULL); // A program that didn't read it says so itself
        CloseHandle(fed_write);
    }
    if (!started) {
        CloseHandle(read_end);
        return -1;
    }
    size_t used = 0;
    for (;;) {
        char chunk[4096];
        DWORD got = 0;
        if (!ReadFile(read_end, chunk, sizeof chunk, &got, NULL) || got == 0) break;
        const size_t n = used + got < size - 1 ? got : size - 1 - used;
        memcpy(out + used, chunk, n);
        used += n;
    }
    out[used] = '\0';
    CloseHandle(read_end);
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
    return (int)code;
}

int sys_capture(const char *const *argv, char *out, const size_t size)
{
    return capture(argv, NULL, NULL, out, size, false);
}

int sys_capture_all(const char *const *argv, char *out, const size_t size)
{
    return capture(argv, NULL, NULL, out, size, true);
}

int sys_capture_fed(const char *const *argv, const char *cwd, const char *fed, char *out, const size_t size)
{
    return strlen(fed) <= SYS_FED_MOST ? capture(argv, cwd, fed, out, size, false) : -1;
}

uint32_t sys_pid(void)
{
    return (uint32_t)GetCurrentProcessId();
}

bool sys_process_alive(const uint32_t pid)
{
    const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
    if (!process) return GetLastError() == ERROR_ACCESS_DENIED; // Someone else's
    DWORD code = 0;
    const bool alive = GetExitCodeProcess(process, &code) && code == STILL_ACTIVE;
    CloseHandle(process);
    return alive;
}

#else

// A program started here has nothing of this one's open but what it reads and prints. A pipe another thread is making
// at that moment would be open in it too, and what reads that pipe to its end would wait for this program as well: on
// macOS, where popen's pipes are handed on, a fetch waited so for a whole compile.
static void let_go_of_files(void)
{
    for (int file = 3; file < 1024; file++) close(file); // More than purr has open
}

// A pipe the programs started here don't get, but as what they read or print
static bool own_pipe(int ends[2])
{
#ifdef __linux__
    return pipe2(ends, O_CLOEXEC) == 0;
#else
    if (pipe(ends) != 0) return false;
    if (fcntl(ends[0], F_SETFD, FD_CLOEXEC) == 0 && fcntl(ends[1], F_SETFD, FD_CLOEXEC) == 0) return true;
    close(ends[0]);
    close(ends[1]);
    return false;
#endif
}

int sys_run(const char *const *argv, const char *cwd, const bool quiet)
{
    if (heard_by && !quiet && !cwd) return run_heard(argv);
    const pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        if (cwd && chdir(cwd) != 0) _exit(127);
        if (quiet) {
            const int null_file = open("/dev/null", O_WRONLY);
            if (null_file >= 0) {
                dup2(null_file, 1);
                dup2(null_file, 2);
            }
        }
        let_go_of_files();
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) return -1;
    if (WIFEXITED(status)) return WEXITSTATUS(status) == 127 ? -1 : WEXITSTATUS(status);
    return 1;
}

struct sys_process {
    pid_t pid;
    // For a program whose words are kept (sys_start_kept): the pipe's end to
    // read, and what was read of it so far
    int said;
    char *text;
    size_t len;
    size_t cap;
    bool family; // It leads a group of its own, which ends with it (sys_start_family)
};

sys_process *sys_start(const char *const *argv, const char *cwd)
{
    const pid_t pid = fork();
    if (pid < 0) return NULL;
    if (pid == 0) {
        if (cwd && chdir(cwd) != 0) _exit(127);
        let_go_of_files();
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    sys_process *p = calloc(1, sizeof *p);
    if (!p) abort();
    p->pid = pid;
    p->said = -1;
    return p;
}

static sys_process *start_kept(const char *const *argv, const bool family)
{
    int fds[2];
    if (!own_pipe(fds)) return NULL;
    const pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return NULL;
    }
    if (pid == 0) {
        if (family) {
            setpgid(0, 0);
            const int nothing = open("/dev/null", O_RDONLY); // This program's input is its own
            if (nothing >= 0) dup2(nothing, 0);
        }
        dup2(fds[1], 1);
        dup2(fds[1], 2);
        let_go_of_files();
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    if (family) setpgid(pid, pid); // Whichever of the two comes first
    close(fds[1]);
    sys_process *p = calloc(1, sizeof *p);
    if (!p) abort();
    p->pid = pid;
    p->said = fds[0];
    p->family = family;
    return p;
}

sys_process *sys_start_kept(const char *const *argv)
{
    return start_kept(argv, false);
}

sys_process *sys_start_family(const char *const *argv)
{
    return start_kept(argv, true);
}

int sys_wait_any_timeout(sys_process *const *processes, const int count, const int timeout_ms, int *code, char **said)
{
    struct pollfd fds[SYS_AT_ONCE];
    if (count < 1 || count > SYS_AT_ONCE) return -1;
    const int64_t deadline = timeout_ms >= 0 ? sys_now_ms() + timeout_ms : -1;
    for (;;) {
        int wait_ms = -1;
        if (timeout_ms >= 0) {
            const int64_t left = deadline - sys_now_ms();
            wait_ms = left > 0 ? (int)left : 0;
        }
        for (int i = 0; i < count; i++) fds[i] = (struct pollfd){.fd = processes[i]->said, .events = POLLIN};
        const int ready = poll(fds, (nfds_t)count, wait_ms);
        if (ready < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (ready == 0) return -2;
        for (int i = 0; i < count; i++) {
            if (!fds[i].revents) continue;
            sys_process *p = processes[i];
            if (p->len + 4096 + 1 > p->cap) {
                p->cap = p->cap * 2 + 8192;
                p->text = realloc(p->text, p->cap);
                if (!p->text) abort();
            }
            const ssize_t got = read(p->said, p->text + p->len, 4096);
            if (got > 0) {
                p->len += (size_t)got;
                continue;
            }
            if (got < 0 && errno == EINTR) continue;
            // It let go of where it prints: it has ended, or is about to.
            close(p->said);
            int status = 0;
            pid_t done;
            do {
                done = waitpid(p->pid, &status, 0);
            } while (done < 0 && errno == EINTR);
            *code = done == p->pid && WIFEXITED(status) ? (WEXITSTATUS(status) == 127 ? -1 : WEXITSTATUS(status)) : 1;
            p->text[p->len] = 0;
            *said = p->text;
            free(p);
            return i;
        }
    }
}

int sys_wait_any(sys_process *const *processes, const int count, int *code, char **said)
{
    return sys_wait_any_timeout(processes, count, -1, code, said);
}

int sys_processors(void)
{
    const long n = sysconf(_SC_NPROCESSORS_ONLN);
    return n > 0 ? (int)n : 1;
}

bool sys_wait(sys_process *p, const int ms, int *code)
{
    for (int waited = 0;; waited += 10) {
        int status = 0;
        const pid_t done = waitpid(p->pid, &status, WNOHANG);
        if (done < 0 && errno == EINTR) continue;
        if (done == p->pid || done < 0) {
            *code = done == p->pid && WIFEXITED(status) ? WEXITSTATUS(status) : 1;
            free(p);
            return true;
        }
        if (waited >= ms) return false;
        const struct timespec nap = {0, 10 * 1000000};
        nanosleep(&nap, NULL);
    }
}

void sys_kill(sys_process *p)
{
    if (p->family) kill(-p->pid, SIGKILL);
    else kill(p->pid, SIGTERM);
    int status = 0;
    while (waitpid(p->pid, &status, 0) < 0 && errno == EINTR) {}
    if (p->said >= 0) close(p->said);
    free(p->text);
    free(p);
}

// What a program prints into `out`, with its errors too when `errors`. `fed` is all it reads from its input, NULL for
// purr's own: written before the program is there, as a pipe holds SYS_FED_MOST bytes, so one that never started or
// ended early can't end purr with a broken pipe.
static int capture(const char *const *argv, const char *cwd, const char *fed, char *out, const size_t size, const bool errors)
{
    int fds[2], input[2] = {-1, -1};
    if (!own_pipe(fds)) return -1;
    bool ok = true;
    if (fed) {
        ok = own_pipe(input);
        if (ok) {
            const size_t len = strlen(fed);
            ok = write(input[1], fed, len) == (ssize_t)len;
            close(input[1]);
        }
    }
    const pid_t pid = ok ? fork() : -1;
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        if (input[0] >= 0) close(input[0]);
        return -1;
    }
    if (pid == 0) {
        if (cwd && chdir(cwd) != 0) _exit(127);
        if (fed) dup2(input[0], 0);
        dup2(fds[1], 1);
        if (errors) {
            dup2(fds[1], 2);
        } else {
            const int null_file = open("/dev/null", O_WRONLY);
            if (null_file >= 0) dup2(null_file, 2);
        }
        let_go_of_files();
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    close(fds[1]);
    if (fed) close(input[0]);
    size_t used = 0;
    for (;;) {
        char chunk[4096];
        const ssize_t got = read(fds[0], chunk, sizeof chunk);
        if (got <= 0) break;
        const size_t n = used + (size_t)got < size - 1 ? (size_t)got : size - 1 - used;
        memcpy(out + used, chunk, n);
        used += n;
    }
    out[used] = '\0';
    close(fds[0]);
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) return -1;
    if (WIFEXITED(status)) return WEXITSTATUS(status) == 127 ? -1 : WEXITSTATUS(status);
    return 1;
}

int sys_capture(const char *const *argv, char *out, const size_t size)
{
    return capture(argv, NULL, NULL, out, size, false);
}

int sys_capture_all(const char *const *argv, char *out, const size_t size)
{
    return capture(argv, NULL, NULL, out, size, true);
}

int sys_capture_fed(const char *const *argv, const char *cwd, const char *fed, char *out, const size_t size)
{
    return strlen(fed) <= SYS_FED_MOST ? capture(argv, cwd, fed, out, size, false) : -1;
}

uint32_t sys_pid(void)
{
    return (uint32_t)getpid();
}

bool sys_process_alive(const uint32_t pid)
{
    return kill((pid_t)pid, 0) == 0 || errno == EPERM;
}

#endif

struct sys_thread {
    void (*fn)(void *user);
    void *user;
#ifdef _WIN32
    HANDLE handle;
#else
    pthread_t handle;
#endif
};

#ifdef _WIN32
static DWORD WINAPI sys_thread_trampoline(void *arg)
#else
static void *sys_thread_trampoline(void *arg)
#endif
{
    sys_thread *t = arg;
    t->fn(t->user);
    return 0;
}

sys_thread *sys_thread_start(void (*fn)(void *user), void *user)
{
    sys_thread *t = calloc(1, sizeof *t);
    if (!t) abort();
    t->fn = fn;
    t->user = user;
#ifdef _WIN32
    t->handle = CreateThread(NULL, 0, sys_thread_trampoline, t, 0, NULL);
    if (!t->handle) {
        free(t);
        return NULL;
    }
#else
    // As much stack as the program's own: a build can be on it, the compiler and clang both, which go as deep as the
    // code is nested. (On Windows it has what the program's file says: purr_deep_stack, compiler/CMakeLists.txt.)
    pthread_attr_t with;
    bool started = pthread_attr_init(&with) == 0;
    if (started) {
        started = pthread_attr_setstacksize(&with, 10u << 20) == 0
            && pthread_create(&t->handle, &with, sys_thread_trampoline, t) == 0;
        pthread_attr_destroy(&with);
    }
    if (!started) {
        free(t);
        return NULL;
    }
#endif
    return t;
}

void sys_thread_join(sys_thread *thread)
{
    if (!thread) return;
#ifdef _WIN32
    WaitForSingleObject(thread->handle, INFINITE);
    CloseHandle(thread->handle);
#else
    pthread_join(thread->handle, NULL);
#endif
    free(thread);
}

struct sys_gate {
#ifdef _WIN32
    SRWLOCK lock;
    CONDITION_VARIABLE wake;
#else
    pthread_mutex_t lock;
    pthread_cond_t wake;
#endif
};

sys_gate *sys_gate_new(void)
{
    sys_gate *g = calloc(1, sizeof *g);
    if (!g) abort();
#ifdef _WIN32
    InitializeSRWLock(&g->lock);
    InitializeConditionVariable(&g->wake);
#else
    if (pthread_mutex_init(&g->lock, NULL) != 0 || pthread_cond_init(&g->wake, NULL) != 0) abort();
#endif
    return g;
}

void sys_gate_free(sys_gate *g)
{
    if (!g) return;
#ifndef _WIN32
    pthread_cond_destroy(&g->wake);
    pthread_mutex_destroy(&g->lock);
#endif
    free(g);
}

void sys_gate_lock(sys_gate *g)
{
#ifdef _WIN32
    AcquireSRWLockExclusive(&g->lock);
#else
    pthread_mutex_lock(&g->lock);
#endif
}

void sys_gate_unlock(sys_gate *g)
{
#ifdef _WIN32
    ReleaseSRWLockExclusive(&g->lock);
#else
    pthread_mutex_unlock(&g->lock);
#endif
}

void sys_gate_wait(sys_gate *g)
{
#ifdef _WIN32
    SleepConditionVariableSRW(&g->wake, &g->lock, INFINITE, 0);
#else
    pthread_cond_wait(&g->wake, &g->lock);
#endif
}

void sys_gate_wake(sys_gate *g)
{
#ifdef _WIN32
    WakeAllConditionVariable(&g->wake);
#else
    pthread_cond_broadcast(&g->wake);
#endif
}

struct sys_lock {
#ifdef _WIN32
    HANDLE file;
#else
    int file;
#endif
};

sys_lock *sys_lock_file(const char *path)
{
    sys_lock *lock = malloc(sizeof *lock);
    if (!lock) abort();
#ifdef _WIN32
    // Shared with nobody; handles are never inherited.
    lock->file = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (lock->file != INVALID_HANDLE_VALUE) return lock;
#else
    // Closed in the programs purr starts, which would otherwise hold it too
    lock->file = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (lock->file >= 0 && flock(lock->file, LOCK_EX | LOCK_NB) == 0) return lock;
    if (lock->file >= 0) close(lock->file);
#endif
    free(lock);
    return NULL;
}

void sys_unlock(sys_lock *lock)
{
#ifdef _WIN32
    CloseHandle(lock->file);
#else
    close(lock->file);
#endif
    free(lock);
}

// Lines typed into the terminal: a thread reads them, and hands each one over
// through `typed`, waiting until it's taken.
static char typed[256];
static int typed_ready; // Read and written atomically

static bool read_typed_line(char *line, const size_t size)
{
    // A detached fgets reader holds stdin's FILE lock while waiting. libc's
    // exit cleanup can then block on that lock after the watched game exits.
    size_t used = 0;
    while (used + 1 < size) {
        char byte;
#ifdef _WIN32
        DWORD got = 0;
        const HANDLE input = (HANDLE)_get_osfhandle(_fileno(stdin));
        if (!ReadFile(input, &byte, 1, &got, NULL) || got == 0) break;
#else
        ssize_t got;
        do { got = read(STDIN_FILENO, &byte, 1); } while (got < 0 && errno == EINTR);
        if (got <= 0) break;
#endif
        line[used++] = byte;
        if (byte == '\n') break;
    }
    line[used] = '\0';
    return used != 0;
}

#ifdef _WIN32
static DWORD WINAPI read_lines(void *unused)
#else
static void *read_lines(void *unused)
#endif
{
    (void)unused;
    char line[sizeof typed];
    while (read_typed_line(line, sizeof line)) {
        while (__atomic_load_n(&typed_ready, __ATOMIC_ACQUIRE)) {
#ifdef _WIN32
            Sleep(20);
#else
            const struct timespec nap = {0, 20 * 1000000};
            nanosleep(&nap, NULL);
#endif
        }
        line[strcspn(line, "\r\n")] = '\0';
        memcpy(typed, line, sizeof typed);
        __atomic_store_n(&typed_ready, 1, __ATOMIC_RELEASE);
    }
    return 0;
}

void sys_read_lines(void)
{
#ifdef _WIN32
    const HANDLE thread = CreateThread(NULL, 0, read_lines, NULL, 0, NULL);
    if (thread) CloseHandle(thread);
#else
    pthread_t thread;
    if (pthread_create(&thread, NULL, read_lines, NULL) == 0) pthread_detach(thread);
#endif
}

void *sys_library_open(const char *path)
{
#ifdef _WIN32
    HMODULE library = NULL;
    ULONGLONG since = 0;
    do {
        library = LoadLibraryA(path);
    } while (!library && purr_held_again(path, NULL, GetLastError(), &since, PURR_HELD_MOST));
    return (void *)library;
#else
    return dlopen(path, RTLD_NOW | RTLD_LOCAL);
#endif
}

void (*sys_library_find(void *library, const char *name))(void)
{
    void (*fn)(void) = NULL;
    if (!library) return NULL;
#ifdef _WIN32
    const FARPROC found = GetProcAddress((HMODULE)library, name);
#else
    void *found = dlsym(library, name);
#endif
    if (found) memcpy(&fn, &found, sizeof fn);
    return fn;
}

void sys_library_close(void *library)
{
    if (!library) return;
#ifdef _WIN32
    FreeLibrary((HMODULE)library);
#else
    dlclose(library);
#endif
}

int64_t sys_read_input(void *out, const size_t room)
{
#ifdef _WIN32
    DWORD got = 0;
    const HANDLE input = (HANDLE)_get_osfhandle(_fileno(stdin));
    return ReadFile(input, out, (DWORD)room, &got, NULL) ? (int64_t)got : 0;
#else
    ssize_t got;
    do { got = read(STDIN_FILENO, out, room); } while (got < 0 && errno == EINTR);
    return got > 0 ? (int64_t)got : 0;
#endif
}

char *sys_machine_name(void)
{
    char name[256] = "";
#ifdef _WIN32
    DWORD size = sizeof name;
    if (!GetComputerNameA(name, &size)) name[0] = '\0';
#else
    if (gethostname(name, sizeof name - 1) != 0) name[0] = '\0';
#endif
    return copy(name);
}

void sys_sleep_ms(const int ms)
{
#ifdef _WIN32
    Sleep((DWORD)(ms > 0 ? ms : 0));
#else
    const struct timespec nap = {ms / 1000, (long)(ms % 1000) * 1000000L};
    nanosleep(&nap, NULL);
#endif
}

bool sys_typed_line(char *out, const size_t size)
{
    if (!__atomic_load_n(&typed_ready, __ATOMIC_ACQUIRE)) return false;
    snprintf(out, size, "%s", typed);
    __atomic_store_n(&typed_ready, 0, __ATOMIC_RELEASE);
    return true;
}

bool sys_open_in_browser(const char *page)
{
#if defined(_WIN32)
    const char *const argv[] = {"cmd.exe", "/c", "start", "", page, NULL};
#elif defined(__APPLE__)
    const char *const argv[] = {"open", page, NULL};
#else
    const char *const argv[] = {"xdg-open", page, NULL};
#endif
    return sys_run(argv, NULL, true) == 0;
}

char *sys_which(const char *name)
{
    const char *path = getenv("PATH");
    if (!path) return NULL;
#ifdef _WIN32
    const char separator = ';';
    const char *const extensions[] = {"", ".exe", ".bat", ".cmd"};
#else
    const char separator = ':';
    const char *const extensions[] = {""};
#endif
    const char *start = path;
    for (;;) {
        const char *end = strchr(start, separator);
        const size_t n = end ? (size_t)(end - start) : strlen(start);
        if (n > 0) {
            char dir[4096];
            snprintf(dir, sizeof dir, "%.*s", (int)n, start);
            for (size_t e = 0; e < sizeof extensions / sizeof extensions[0]; e++) {
                char candidate[4200];
                snprintf(candidate, sizeof candidate, "%s/%s%s", dir, name, extensions[e]);
                if (sys_exists(candidate) && !sys_is_dir(candidate)) {
                    char *out = copy(candidate);
                    to_forward_slashes(out);
                    return out;
                }
            }
        }
        if (!end) return NULL;
        start = end + 1;
    }
}
