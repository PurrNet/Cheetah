#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__wasm__)
#define _DEFAULT_SOURCE
#endif

#include "purr/serve.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/pack.h"
#include "purr/page.h"
#include "purr/platform.h"
#include "purr/recording.h"
#include "purr/shard_coordinator.h"
#include "purr/shards.h"
#include "purr/time.h"
#include "authenticator.h"
#include "own_file.h"

#if defined(__wasm__) || defined(__ANDROID__)
int purr_serve(const purr_serve_desc *desc)
{
    (void)desc;
    fputs("purr: dedicated server executables are desktop builds\n", stderr);
    return 2;
}
#else

#include <signal.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#include <io.h>
#include "purr/internal/held_file.h"
#elif defined(__APPLE__)
#include <dirent.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#endif

static volatile sig_atomic_t serve_stopped;

static void serve_stop(const int signal_number)
{
    (void)signal_number;
    serve_stopped = 1;
}

static bool serve_number(const char *text, const uint32_t most, uint32_t *out)
{
    uint64_t n = 0;
    if (!*text) return false;
    for (; *text; text++) {
        if (*text < '0' || *text > '9') return false;
        n = n * 10u + (unsigned)(*text - '0');
        if (n > most) return false;
    }
    *out = (uint32_t)n;
    return true;
}

static bool serve_secure(void *user, const purr_address peer)
{
    (void)user;
    return peer.kind == PURR_ADDRESS_ROOM; // WebRTC's authenticated DTLS channel.
}

// The path of what's beside this program by `name` and `extension`; with no name, this program's own (a copy of a
// server under another name has an authenticator of its own)
static bool serve_beside(const char *name, const char *extension, char *path, const size_t size)
{
#ifdef _WIN32
    const DWORD length = GetModuleFileNameA(NULL, path, (DWORD)size);
    if (!length || length >= size) return false;
#elif defined(__APPLE__)
    uint32_t executable_room = (uint32_t)size;
    if (_NSGetExecutablePath(path, &executable_room)) return false;
#else
    const ssize_t length = readlink("/proc/self/exe", path, size - 1u);
    if (length < 0 || (size_t)length >= size - 1u) return false;
    path[length] = 0;
#endif
    char *base = path;
    for (char *p = path; *p; p++) if (*p == '/' || *p == '\\') base = p + 1;
    if (!name) {
        const size_t n = strlen(base);
        const size_t extra = strlen(extension);
        char *end = base + n;
        if (n > 4u && (strcmp(end - 4, ".exe") == 0 || strcmp(end - 4, ".EXE") == 0)) end -= 4;
        if ((size_t)(end - path) + extra + 2u > size) return false;
        *end = '.';
        memcpy(end + 1, extension, extra + 1u);
        return true;
    }
    const size_t room = size - (size_t)(base - path);
    const int written = snprintf(base, room, "%s.%s", name, extension);
    return written >= 0 && (size_t)written < room;
}

// What every match starts with (--opening): Main's start, and the commands the file has, which the program that wrote it
// gave a start of its own (purr_embed_opening_take)
static struct {
    uint8_t *bytes; // The game's start, for as long as the server runs
} serve_opening;

static bool serve_open_with(void *user, const purr_hosting_request *request, purr_server_desc *match)
{
    (void)user;
    (void)request;
    match->start = serve_opening.bytes;
    return true;
}

static bool serve_read_opening(const purr_game *game, const char *path)
{
    if (!game->start_opening || !game->opening_bytes) {
        fputs("purr: --opening: this game's matches start with nothing, so there's nothing to open them with\n", stderr);
        return false;
    }
    FILE *f = fopen(path, "rb" PURR_OWN_FILE);
    if (!f) {
        fprintf(stderr, "purr: --opening: can't open %s\n", path);
        return false;
    }
    uint8_t *start = calloc(1, game->start_size);
    uint8_t *at = start ? start + game->start_opening + 2u * sizeof(uint32_t) : NULL;
    const size_t size = at ? fread(at, 1, game->opening_bytes, f) : 0;
    const bool whole = at && !ferror(f) && fgetc(f) == EOF;
    fclose(f);
    if (!whole) {
        fprintf(stderr, "purr: --opening: %s is more than a match of this game opens with (%u bytes)\n", path, (unsigned)game->opening_bytes);
        free(start);
        return false;
    }
    memcpy(start, &(int32_t){-1}, sizeof(int32_t)); // Main's: a purr_start's scene is its first field
    memcpy(start + game->start_opening, &(uint32_t){(uint32_t)size}, sizeof(uint32_t));
    serve_opening.bytes = start;
    return true;
}

// The program that started this one, to stop with (--parent): its number is another's once it's gone, so it's held
#ifdef _WIN32
static HANDLE serve_parent;
#else
static pid_t serve_parent;
#endif

static void serve_watch_parent(const uint32_t pid)
{
#ifdef _WIN32
    serve_parent = OpenProcess(SYNCHRONIZE, FALSE, pid);
#else
    serve_parent = (pid_t)pid;
#endif
}

static bool serve_parent_gone(void)
{
#ifdef _WIN32
    return !serve_parent || WaitForSingleObject(serve_parent, 0) == WAIT_OBJECT_0;
#else
    return kill(serve_parent, 0) != 0 && errno == ESRCH;
#endif
}

// The file that says to go on (--while), which the program that started this one deletes to stop it: Windows has no
// signal that asks a program with no console to end. Looked for a few times a second
static bool serve_goes_on(const char *file, const double now)
{
    static double next;
    if (now < next) return true;
    next = now + 0.05;
#ifdef _WIN32
    return _access(file, 0) == 0;
#else
    return access(file, F_OK) == 0;
#endif
}

static bool serve_load(const purr_serve_desc *desc)
{
    if (!desc->assets) return true;
    char path[4096];
    if (!serve_beside(desc->pack_name, "pack", path, sizeof path)) return false;
    FILE *f = fopen(path, "rb" PURR_OWN_FILE);
    if (!f) { fprintf(stderr, "purr: cannot open server assets at %s\n", path); return false; }
    bool ok = fseek(f, 0, SEEK_END) == 0;
    const long size = ok ? ftell(f) : -1;
    ok = size >= 0 && (uint64_t)size <= UINT32_MAX && fseek(f, 0, SEEK_SET) == 0;
    uint8_t *bytes = ok ? malloc((size_t)size ? (size_t)size : 1u) : NULL;
    ok = bytes && fread(bytes, 1, (size_t)size, f) == (size_t)size;
    fclose(f);
    if (ok) ok = desc->assets(bytes, (size_t)size);
    free(bytes);
    return ok;
}

// A sharded world's journal in a folder (--shard-journal): `checkpoint`, and
// `shard-<id>.log`, each a head (SERVE_LOG_HEAD bytes: "TSLG", a version, the
// world's name, the number of the checkpoint its records follow, the shard)
// then a u32 size and a record, over and over, from the checkpoint on. On
// starting, a folder with a checkpoint is the world again, for the build that
// made the checkpoint (purr_shard_checkpoint_id). The world's store is the
// folder's `store`, so the folder is all of the world.
#define SERVE_LOG_MAGIC 0x474c5354u // "TSLG"
#define SERVE_LOG_VERSION 1u
#define SERVE_LOG_HEAD 32u

typedef struct serve_kept {
    uint32_t shard;
    uint8_t *bytes;
    uint32_t *records; // Where each whole record's size is in `bytes`
    uint32_t count;
} serve_kept;

typedef struct serve_world {
    purr_hosting *host;
    const char *folder;
    FILE **logs;
    uint32_t log_room;
    // The shards whose logs the folder had on starting, whatever their ids: the next checkpoint removes them
    uint32_t *left;
    uint32_t left_count;
    bool written; // Records since the last flush
    bool made;    // A log made since the last flush: the folder has a new name to keep
    bool failed;
    // What a log made now says it follows: the world, and its last checkpoint kept here
    uint64_t world_id[2];
    uint32_t sequence;
    // Recovering: the records of each log the folder had, as read
    serve_kept *read;
    uint32_t read_count;
    uint32_t read_last; // The one asked for last, as a shard's records are asked for in turn
} serve_world;

static purr_server *serve_world_start(void *user, const uint32_t shard, const purr_server_desc *d, uint64_t *match)
{
    return purr_shards_hosting_start(((serve_world *)user)->host, shard, d, match);
}

static void serve_world_stop(void *user, const uint32_t shard, const uint64_t match)
{
    purr_shards_hosting_stop(((serve_world *)user)->host, shard, match);
}

static void serve_path(char *out, const size_t size, const char *folder, const char *name)
{
    snprintf(out, size, "%s/%s", folder, name);
}

static bool serve_sync(FILE *f)
{
    if (fflush(f) != 0) return false;
#ifdef _WIN32
    return _commit(_fileno(f)) == 0;
#else
    return fsync(fileno(f)) == 0;
#endif
}

// A file made, moved or removed in the folder is kept once the folder is: its names are the folder's own data
// where a file's sync doesn't cover them. (Windows keeps them with the file: MOVEFILE_WRITE_THROUGH, _commit.)
static bool serve_sync_folder(const char *folder)
{
#ifdef _WIN32
    (void)folder;
    return true;
#else
    const int fd = open(folder, O_RDONLY);
    if (fd < 0) return false;
    const bool ok = fsync(fd) == 0;
    close(fd);
    return ok;
#endif
}

static bool serve_is_folder(const char *path)
{
#ifdef _WIN32
    const DWORD found = GetFileAttributesA(path);
    return found != INVALID_FILE_ATTRIBUTES && (found & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

// Makes the journal's folder where it isn't there (the one it's in is): NULL, or why it can't be
static const char *serve_make_folder(const char *folder)
{
    if (serve_is_folder(folder)) return NULL;
#ifdef _WIN32
    const bool made = _mkdir(folder) == 0;
#else
    const bool made = mkdir(folder, 0777) == 0;
#endif
    const int why = made ? 0 : errno;
    if (made) { // Its own name is kept once the folder it's in is, where this may read that
        char above[4096];
        serve_path(above, sizeof above, folder, "..");
        (void)serve_sync_folder(above);
    }
    return made || serve_is_folder(folder) ? NULL
         : why == ENOENT                   ? "the folder it's in doesn't exist"
         : why == EEXIST                   ? "a file has its name"
                                           : strerror(why);
}

static void serve_u32(uint8_t *out, const uint32_t v)
{
    for (uint32_t k = 0; k < 4u; k++) out[k] = (uint8_t)(v >> (8u * k));
}

static void serve_u64(uint8_t *out, const uint64_t v)
{
    for (uint32_t k = 0; k < 8u; k++) out[k] = (uint8_t)(v >> (8u * k));
}

static uint32_t serve_get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint64_t serve_get_u64(const uint8_t *p)
{
    return (uint64_t)serve_get_u32(p) | (uint64_t)serve_get_u32(p + 4u) << 32;
}

static FILE *serve_log(serve_world *j, const uint32_t shard, const char *mode)
{
    if (shard >= j->log_room) {
        const uint32_t room = shard + 8u;
        FILE **grown = realloc(j->logs, room * sizeof *grown);
        if (!grown) purr_out_of_memory();
        memset(grown + j->log_room, 0, (room - j->log_room) * sizeof *grown);
        j->logs = grown;
        j->log_room = room;
    }
    if (!j->logs[shard]) {
        char name[32], path[4096];
        snprintf(name, sizeof name, "shard-%u.log", (unsigned)shard);
        serve_path(path, sizeof path, j->folder, name);
        FILE *f = j->logs[shard] = fopen(path, mode);
        if (!f) {
            fprintf(stderr, "purr: cannot write the shard journal %s\n", path);
            j->failed = true;
        } else if (fseek(f, 0, SEEK_END) != 0 || ftell(f) < 0) {
            j->failed = true;
        } else if (ftell(f) == 0) { // A new log: whose records it has, and which checkpoint they follow
            uint8_t head[SERVE_LOG_HEAD];
            serve_u32(head, SERVE_LOG_MAGIC);
            serve_u32(head + 4u, SERVE_LOG_VERSION);
            serve_u64(head + 8u, j->world_id[0]);
            serve_u64(head + 16u, j->world_id[1]);
            serve_u32(head + 24u, j->sequence);
            serve_u32(head + 28u, shard);
            if (fwrite(head, 1, sizeof head, f) != sizeof head) j->failed = true;
            j->made = true;
        }
    }
    return j->logs[shard];
}

static void serve_record(void *user, const uint32_t shard, const uint32_t tick, const uint8_t *record, const uint32_t size)
{
    (void)tick;
    serve_world *j = user;
    FILE *f = serve_log(j, shard, "ab" PURR_OWN_FILE);
    const uint8_t length[4] = {(uint8_t)size, (uint8_t)(size >> 8), (uint8_t)(size >> 16), (uint8_t)(size >> 24)};
    if (f && (fwrite(length, 1, 4, f) != 4 || fwrite(record, 1, size, f) != size)) j->failed = true;
    j->written = true;
}

// Every record so far on the disk before anything the shards sent goes on;
// a journal that can't be kept stops the server, rather than go on unkept.
// An update with no tick wrote nothing: syncing then would cost a flush of
// the disk's cache on Windows, an update at a time.
static void serve_flush(void *user)
{
    serve_world *j = user;
    for (uint32_t i = 0; j->written && i < j->log_room; i++) {
        if (j->logs[i] && !serve_sync(j->logs[i])) j->failed = true;
    }
    if (j->made && !serve_sync_folder(j->folder)) j->failed = true;
    j->written = j->made = false;
    if (j->failed) {
        fputs("purr: cannot write the shard journal; stopping\n", stderr);
        exit(1);
    }
}

static void serve_remove_log(const serve_world *j, const uint32_t shard)
{
    char name[32], path[4096];
    snprintf(name, sizeof name, "shard-%u.log", (unsigned)shard);
    serve_path(path, sizeof path, j->folder, name);
    if (remove(path) != 0 && errno != ENOENT) {
        fprintf(stderr, "purr: cannot remove the shard journal %s; stopping\n", path);
        exit(1);
    }
}

// Every shard's log goes: the ones open, and the ones the folder had on starting
static void serve_remove_logs(serve_world *j)
{
    for (uint32_t i = 0; i < j->log_room; i++) {
        if (!j->logs[i]) continue;
        fclose(j->logs[i]);
        j->logs[i] = NULL;
        serve_remove_log(j, i);
    }
    for (uint32_t i = 0; i < j->left_count; i++) serve_remove_log(j, j->left[i]);
    free(j->left);
    j->left = NULL;
    j->left_count = 0;
}

// A checkpoint goes in whole beside the last, then over it, and the records
// before it go
static void serve_checkpoint(void *user, const uint8_t *data, const uint32_t size)
{
    serve_world *j = user;
    char path[4096], next[4096];
    serve_path(path, sizeof path, j->folder, "checkpoint");
    serve_path(next, sizeof next, j->folder, "checkpoint.next");
    FILE *f = fopen(next, "wb" PURR_OWN_FILE);
    const bool written = f && fwrite(data, 1, size, f) == size && serve_sync(f);
    if (f) fclose(f);
#ifdef _WIN32
    bool moved = false;
    for (ULONGLONG since = 0; written && !moved;) {
        moved = MoveFileExA(next, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
        if (!moved && !purr_held_again(path, NULL, GetLastError(), &since, PURR_HELD_MOST)) break;
    }
#else
    const bool moved = written && rename(next, path) == 0;
#endif
    if (!moved || !serve_sync_folder(j->folder)) {
        fprintf(stderr, "purr: cannot write the shard checkpoint %s; stopping\n", path);
        exit(1);
    }
    // The logs made from here on follow this checkpoint, and say so
    purr_shard_checkpoint_id id;
    if (purr_shard_checkpoint_identity(data, size, &id)) {
        j->world_id[0] = id.world_id[0];
        j->world_id[1] = id.world_id[1];
        j->sequence = id.sequence;
    }
    serve_remove_logs(j); // The records before it go
}

// A file beside the journal's, written whole and kept: false, with nothing of that name left half written
static bool serve_write(const char *folder, const char *name, const uint8_t *data, const uint32_t size)
{
    char path[4096];
    serve_path(path, sizeof path, folder, name);
    FILE *f = fopen(path, "wb" PURR_OWN_FILE);
    const bool written = f && fwrite(data, 1, size, f) == size && serve_sync(f);
    if (f) fclose(f);
    if (!written) remove(path);
    return written && serve_sync_folder(folder);
}

static void serve_hex(char *out, const uint8_t *bytes, const uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) snprintf(out + 2u * i, 3u, "%02x", (unsigned)bytes[i]);
}

// A journal file's bytes. A file that isn't there is told from one that is and can't be read: the first is a
// shard with no records (or a folder with no world yet), the second a world that mustn't be gone on from
// without it. `why` says what kept an unreadable one from being read.
typedef enum serve_got { SERVE_ABSENT, SERVE_READ, SERVE_UNREADABLE } serve_got;

static serve_got serve_read(const char *path, uint8_t **bytes, uint32_t *size, const char **why)
{
    *bytes = NULL;
    *size = 0;
    errno = 0;
    FILE *f = fopen(path, "rb" PURR_OWN_FILE);
    if (!f) {
        if (errno == ENOENT) return SERVE_ABSENT;
        *why = errno ? strerror(errno) : "it couldn't be opened";
        return SERVE_UNREADABLE;
    }
    *why = NULL;
#ifndef _WIN32
    // A folder opens for reading on these, and some say it's empty
    struct stat st;
    if (fstat(fileno(f), &st) != 0) *why = strerror(errno);
    else if (!S_ISREG(st.st_mode)) *why = "it isn't a file";
#endif
    long n = -1;
    errno = 0;
    if (!*why && (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0))
        *why = errno ? strerror(errno) : "its size couldn't be read";
    if (!*why && (uint64_t)n > UINT32_MAX) *why = "it's over 4 GiB";
    uint8_t *read = NULL;
    if (!*why) {
        read = malloc((size_t)n ? (size_t)n : 1u);
        if (!read) purr_out_of_memory();
        errno = 0;
        if (fread(read, 1, (size_t)n, f) != (size_t)n) *why = errno ? strerror(errno) : "it's cut short";
    }
    fclose(f);
    if (*why) {
        free(read);
        return SERVE_UNREADABLE;
    }
    *bytes = read;
    *size = (uint32_t)n;
    return SERVE_READ;
}

// `shard-<id>.log`'s id, written as serve_log writes it; false for any other name
static bool serve_log_id(const char *name, uint32_t *id)
{
    if (strncmp(name, "shard-", 6u) != 0) return false;
    const char *p = name + 6u;
    if (*p < '0' || *p > '9' || (*p == '0' && p[1] != '.')) return false;
    uint64_t n = 0;
    for (; *p >= '0' && *p <= '9'; p++) {
        n = n * 10u + (unsigned)(*p - '0');
        if (n > UINT32_MAX) return false;
    }
    if (strcmp(p, ".log") != 0) return false;
    *id = (uint32_t)n;
    return true;
}

static void serve_left(serve_world *j, const char *name)
{
    uint32_t id;
    if (!serve_log_id(name, &id)) return;
    uint32_t *grown = realloc(j->left, (j->left_count + 1u) * sizeof *grown);
    if (!grown) purr_out_of_memory();
    j->left = grown;
    j->left[j->left_count++] = id;
}

// Every shard log the folder has, by listing it: ids a merge ended are never given again, so the shards a
// world has can be any distance apart, and a shard started since the checkpoint has a log the checkpoint
// doesn't know of. False when the folder can't be listed; one that isn't there has none.
static bool serve_list(serve_world *j, const char **why)
{
#ifdef _WIN32
    char pattern[4096];
    serve_path(pattern, sizeof pattern, j->folder, "shard-*.log");
    WIN32_FIND_DATAA found;
    const HANDLE list = FindFirstFileA(pattern, &found);
    if (list == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        *why = "Windows wouldn't list it";
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    do serve_left(j, found.cFileName);
    while (FindNextFileA(list, &found));
    const bool ok = GetLastError() == ERROR_NO_MORE_FILES;
    FindClose(list);
    *why = "Windows stopped listing it";
    return ok;
#else
    DIR *list = opendir(j->folder);
    if (!list) {
        *why = strerror(errno);
        return errno == ENOENT;
    }
    for (;;) {
        errno = 0;
        const struct dirent *entry = readdir(list);
        if (!entry) break;
        serve_left(j, entry->d_name);
    }
    const bool ok = errno == 0;
    *why = strerror(errno);
    closedir(list);
    return ok;
#endif
}

static void serve_forget_read(serve_world *j)
{
    for (uint32_t i = 0; i < j->read_count; i++) {
        free(j->read[i].bytes);
        free(j->read[i].records);
    }
    free(j->read);
    j->read = NULL;
    j->read_count = j->read_last = 0;
}

// Every log the folder has, read whole before the world is made again. A log that's there and can't be read
// fails: its shard's ticks since the checkpoint are in it, and going on without them is another world. A
// record a crash cut short at a log's end wasn't kept (nothing its tick sent had gone on) and is passed over.
static bool serve_read_logs(serve_world *j, const purr_shard_checkpoint_id *checkpoint)
{
    j->read = calloc(j->left_count ? j->left_count : 1u, sizeof *j->read);
    if (!j->read) purr_out_of_memory();
    for (uint32_t i = 0; i < j->left_count; i++) {
        char name[32], path[4096];
        snprintf(name, sizeof name, "shard-%u.log", (unsigned)j->left[i]);
        serve_path(path, sizeof path, j->folder, name);
        serve_kept *k = &j->read[j->read_count];
        uint32_t size = 0;
        const char *why = NULL;
        const serve_got got = serve_read(path, &k->bytes, &size, &why);
        if (got == SERVE_ABSENT) continue; // Gone since the folder was listed
        if (got == SERVE_UNREADABLE) {
            fprintf(stderr, "purr: cannot read the shard journal %s (%s), so nothing was changed. Close any program using "
                            "it, or give this user read access, and start the server again\n", path, why);
            return false;
        }
        k->shard = j->left[i];
        j->read_count++;
        uint32_t at = 0, room = 0;
        // Its head: a log is this world's, and follows this checkpoint or one before it. A crash between a
        // checkpoint's move into place and the removal of the logs before it leaves those, which are passed over.
        // Another world's, or one that follows a later checkpoint than the folder has, is a folder put together
        // from two, and nothing is gone on from.
        if (size >= SERVE_LOG_HEAD) {
            const uint8_t *head = k->bytes;
            const uint32_t sequence = serve_get_u32(head + 24u);
            if (serve_get_u32(head) != SERVE_LOG_MAGIC || serve_get_u32(head + 4u) != SERVE_LOG_VERSION) {
                fprintf(stderr, "purr: this server can't read the shard journal %s, so nothing was changed\n", path);
                return false;
            }
            if (serve_get_u64(head + 8u) != checkpoint->world_id[0] || serve_get_u64(head + 16u) != checkpoint->world_id[1]
                || serve_get_u32(head + 28u) != k->shard || sequence > checkpoint->sequence) {
                fprintf(stderr, "purr: the journal %s doesn't match the checkpoint beside it, so nothing was changed. Restore a "
                                "checkpoint and logs that were saved together\n", path);
                return false;
            }
            at = SERVE_LOG_HEAD;
            if (sequence < checkpoint->sequence) {
                fprintf(stderr, "purr: %s is older than the checkpoint, so it's skipped\n", path);
                continue;
            }
        }
        while (at >= SERVE_LOG_HEAD && size - at >= 4u) {
            const uint8_t *p = k->bytes + at;
            const uint32_t n = (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
            if (n > size - at - 4u) break;
            if (k->count == room) {
                room = room ? room * 2u : 64u;
                uint32_t *grown = realloc(k->records, room * sizeof *grown);
                if (!grown) purr_out_of_memory();
                k->records = grown;
            }
            k->records[k->count++] = at;
            at += 4u + n;
        }
        if (at != size)
            fprintf(stderr, "purr: %s ends in %u bytes of an unfinished record, so they're skipped\n",
                    path, (unsigned)(size - at));
    }
    return true;
}

static bool serve_records(void *user, const uint32_t shard, const uint32_t index, const uint8_t **record, uint32_t *size)
{
    serve_world *j = user;
    if (j->read_last >= j->read_count || j->read[j->read_last].shard != shard) {
        uint32_t i = 0;
        while (i < j->read_count && j->read[i].shard != shard) i++;
        if (i == j->read_count) return false; // A shard with no log has no ticks since the checkpoint
        j->read_last = i;
    }
    const serve_kept *k = &j->read[j->read_last];
    if (index >= k->count) return false;
    const uint8_t *p = k->bytes + k->records[index];
    *record = p + 4u;
    *size = (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
    return true;
}

// What a journal folder holds for this build, found by reading all of it and changing none of it
typedef enum serve_found {
    SERVE_NO_WORLD, // Nothing: a new world starts
    SERVE_GOES_ON,  // This build's checkpoint, and the records since
    SERVE_UPGRADES, // Another build's sealed checkpoint, asked for with --shard-upgrade
    SERVE_REFUSED,  // Said why
} serve_found;

static serve_found serve_open(serve_world *j, const purr_game *game, const bool upgrade, uint8_t **checkpoint,
                              uint32_t *checkpoint_size, purr_shard_checkpoint_id *id)
{
    char path[4096];
    serve_path(path, sizeof path, j->folder, "checkpoint");
    const char *why = NULL;
    const serve_got got = serve_read(path, checkpoint, checkpoint_size, &why);
    if (got == SERVE_UNREADABLE) {
        fprintf(stderr, "purr: cannot read the shard checkpoint %s (%s), so nothing was changed. Close any program "
                        "using it, or give this user read access, and start the server again\n", path, why);
        return SERVE_REFUSED;
    }
    if (!serve_list(j, &why)) {
        fprintf(stderr, "purr: cannot list the shard journal folder %s (%s), so nothing was changed\n", j->folder, why);
        return SERVE_REFUSED;
    }
    if (got == SERVE_ABSENT) {
        if (!j->left_count) return SERVE_NO_WORLD;
        // A world's first checkpoint is kept before its first record, so records alone are a folder that lost its
        // checkpoint: what they'd go on from
        fprintf(stderr, "purr: the shard journal in %s has no checkpoint, so nothing was changed. Restore its checkpoint, "
                        "or move the folder away to start a new world\n",
                j->folder);
        return SERVE_REFUSED;
    }
    if (!purr_shard_checkpoint_identity(*checkpoint, *checkpoint_size, id)) {
        fprintf(stderr, "purr: this server can't read the checkpoint %s, so nothing was changed. It's damaged or from "
                        "another version of Purr; start it with the server that wrote it\n", path);
        return SERVE_REFUSED;
    }
    const bool fits = purr_shard_checkpoint_fits(*checkpoint, *checkpoint_size, purr_game_simulation(game), game->hash)
                      == PURR_SHARD_CHECKPOINT_FITS;
    if (!fits) {
        char theirs[17], ours[17];
        serve_hex(theirs, id->simulation, 8u);
        serve_hex(ours, purr_game_simulation(game), 8u);
        if (!upgrade) {
            fprintf(stderr, "purr: the world in %s belongs to another build of the game (simulation %s; this one is %s), so "
                            "nothing was changed. Start that build's server, or to upgrade, stop that server cleanly "
                            "and start this one with --shard-upgrade\n", j->folder, theirs, ours);
            return SERVE_REFUSED;
        }
        if (!id->sealed) {
            fprintf(stderr, "purr: the world in %s (simulation %s) isn't sealed, so nothing was changed. Seal it with that "
                            "build's server (--shard-seal, or start it and stop it), then upgrade\n", j->folder, theirs);
            return SERVE_REFUSED;
        }
        if (id->layout != game->hash) {
            fprintf(stderr, "purr: the world in %s (simulation %s) has a different layout from this build, so "
                            "--shard-upgrade can't upgrade it and nothing was changed\n", j->folder, theirs);
            return SERVE_REFUSED;
        }
    }
    if (!serve_read_logs(j, id)) return SERVE_REFUSED;
    if (fits) return SERVE_GOES_ON;
    for (uint32_t i = 0; i < j->read_count; i++) {
        if (!j->read[i].count) continue;
        fprintf(stderr, "purr: the world in %s has records after its seal, so nothing was changed. Seal it again with the "
                        "build that wrote it\n", j->folder);
        return SERVE_REFUSED;
    }
    return SERVE_UPGRADES;
}

// A world from what serve_open found: the checkpoint and its records run again, or another build's sealed
// checkpoint taken up as this build's. NULL, said why.
static purr_shards *serve_world_from(serve_world *j, const purr_shards_desc *shards, const serve_found found,
                                     const uint8_t *checkpoint, const uint32_t checkpoint_size, const double now)
{
    purr_shards *world = NULL;
    if (found == SERVE_GOES_ON) {
        world = purr_shards_recover(shards, checkpoint, checkpoint_size, serve_records, j, now);
        if (!world)
            fprintf(stderr, "purr: the shard journal in %s doesn't rebuild the same world. Start the server with the --tick-rate it had, or move the folder away to start a new world\n", j->folder);
    } else {
        uint32_t size = 0;
        uint8_t *taken = purr_shard_checkpoint_rewrite(checkpoint, checkpoint_size, NULL, NULL, purr_game_simulation(shards->game),
                                                       shards->game->hash, &size);
        if (taken) world = purr_shards_load(shards, taken, size, now);
        free(taken);
        if (!world) fprintf(stderr, "purr: this build can't load the sealed world in %s\n", j->folder);
    }
    return world;
}

// --shard-verify: whether the folder's world goes on with this build, and where each shard would be. Nothing is
// written, no store is bound and nothing listens. With --shard-upgrade, another build's sealed world is taken
// up in memory and run a while.
static int serve_verify(const purr_serve_desc *desc, const char *folder, const bool upgrade, purr_shards_desc shards)
{
    serve_world kept = {.folder = folder};
    uint8_t *checkpoint = NULL;
    uint32_t checkpoint_size = 0;
    purr_shard_checkpoint_id id;
    const serve_found found = serve_open(&kept, desc->game, upgrade, &checkpoint, &checkpoint_size, &id);
    if (found == SERVE_NO_WORLD) fprintf(stderr, "purr: %s has no world to verify\n", folder);
    purr_shards *world = NULL;
    double now = 1.0;
    if (found == SERVE_GOES_ON || found == SERVE_UPGRADES)
        world = serve_world_from(&kept, &shards, found, checkpoint, checkpoint_size, now);
    for (uint32_t i = 0; world && found == SERVE_UPGRADES && i < 240u; i++) { // Two seconds of it as this build's
        now += 1.0 / 120.0;
        purr_shards_update(world, now);
    }
    if (world) {
        uint32_t size = 0;
        uint8_t *saved = purr_shards_save(world, &size);
        for (uint32_t i = 0; i < purr_shards_count(world); i++) {
            const void *w = purr_shards_world(world, i);
            const uint8_t *bytes = NULL;
            uint32_t n = 0, tick = 0;
            if (!w || !purr_shard_checkpoint_world(saved, size, i, &bytes, &n, &tick)) continue;
            fprintf(stderr, "purr: shard %u at tick %u, world %016llx\n", (unsigned)i, (unsigned)tick,
                    (unsigned long long)desc->game->hash_world(w));
        }
        free(saved);
        fprintf(stderr, found == SERVE_UPGRADES ? "purr: this build can upgrade the sealed world in %s; nothing was written\n"
                                                : "purr: this build can continue the world in %s; nothing was written\n", folder);
        purr_shards_destroy(world);
    }
    const bool verified = world != NULL;
    serve_forget_read(&kept);
    free(kept.left);
    free(checkpoint);
    return verified ? 0 : 1;
}

// --record-matches <folder>: each match kept in a file of the folder as it runs (purr/recording.h), named by this
// run of the server and the match's id, as ids start over with the server: `<run>-<match>.recording`. Off without
// the flag. A sharded world's shards aren't recorded: its journal is what it's kept by (--shard-journal).
typedef struct serve_recorder {
    const purr_game *game;
    const char *folder;
    uint64_t run;
    uint32_t matches, failed;
    uint64_t ticks, bytes;
} serve_recorder;

static void *serve_record_begin(void *user, const uint64_t match, const void *world, const uint32_t tick, const uint32_t tick_rate)
{
    serve_recorder *kept = user;
    char path[4096];
    snprintf(path, sizeof path, "%s/%016llx-%llu.recording", kept->folder, (unsigned long long)kept->run,
             (unsigned long long)match);
    purr_recording_file *r = purr_recording_create(&(purr_recording_desc){.game = kept->game, .tick_rate = tick_rate,
                                                                          .path = path});
    purr_recording_begin(r, world, tick);
    kept->matches++;
    return r;
}

static void serve_record_tick(void *user, void *recording, const uint32_t tick, const uint8_t *record, const uint32_t size)
{
    (void)user;
    purr_recording_tick(recording, tick, record, size);
}

static void serve_record_end(void *user, void *recording)
{
    serve_recorder *kept = user;
    purr_recording_end(recording);
    purr_recording_status was;
    purr_recording_status_of(recording, &was);
    purr_recording_destroy(recording);
    kept->ticks += was.ticks;
    kept->bytes += was.bytes;
    if (was.failed) {
        kept->failed++;
        fprintf(stderr, "purr: --record-matches: %s: %s\n", was.path, was.why);
    } else {
        fprintf(stderr, "purr: match recorded in %s: %u ticks, %llu bytes\n", was.path, (unsigned)was.ticks,
                (unsigned long long)was.bytes);
    }
}

// --replay-match <file>: a recording's ticks run again with this build, with no server, each world checked against
// the hash the recording has of it. The exit code: 0 where every tick came out as recorded, 1 where one didn't or
// couldn't be run, 2 where the file isn't a recording this build replays.
static int serve_replay(const purr_serve_desc *desc, const char *path)
{
    purr_recording_replayed found;
    const uint64_t began = purr_time_now_ns();
    purr_recording_replay_file(&(purr_recording_replay_desc){.game = desc->game, .jobs = purr_platform_jobs()}, path, &found);
    const double seconds = (double)(purr_time_now_ns() - began) * 1e-9;
    char text[512];
    purr_recording_replayed_text(&found, text, sizeof text);
    printf("purr: %s: %s\n", path, text);
    if (found.loaded && found.replayed) {
        printf("purr: %u ticks in %.3f seconds, %.0f a second (%.1f times the match's %u)\n", (unsigned)found.replayed, seconds,
               seconds > 0.0 ? found.replayed / seconds : 0.0,
               seconds > 0.0 && found.about.tick_rate ? found.replayed / seconds / found.about.tick_rate : 0.0,
               (unsigned)found.about.tick_rate);
    }
    fflush(stdout);
    return !found.loaded ? 2 : found.same ? 0 : 1;
}

static void serve_nap(void)
{
#ifdef _WIN32
    Sleep(1);
#else
    const struct timespec pause = {.tv_nsec = 1000000};
    nanosleep(&pause, NULL);
#endif
}

int purr_serve(const purr_serve_desc *desc)
{
    if (!desc || !desc->game || !desc->pack_name) return 2;
    const char *journal = NULL, *record = NULL, *replay = NULL, *command = NULL, *opening = NULL, *while_file = NULL;
    uint32_t port = 7777, frames = 0, parent = 0;
    // A sharded game's world (purr/shards.h): regions along x to start with,
    // each this wide (0: 16 times its reach), and the entities a region's
    // shard owns before it splits (0: never)
    uint32_t regions = 1, shard_width = 0, shard_most = 0;
    bool udp_only = false, here = false, verify = false, seal = false, upgrade = false;
    purr_hosting_desc host = {.game = desc->game, .entropy = purr_platform_entropy, .secure_peer = serve_secure, .tick_rate = desc->tick_rate,
                              .timeout = desc->timeout};
    for (int i = 1; i < desc->argc; i++) {
        const char *a = desc->argv[i];
        if (strcmp(a, "--help") == 0 || strcmp(a, "-h") == 0) {
            printf("Usage: %s [options]\n"
                   "\nOptions:\n"
                   "  --port <n>                  UDP/signaling listen port (default 7777)\n"
                   "  --max-matches <n>           Maximum concurrent matches (1..4096)\n"
                   "  --one-match                 Everyone who asks for a match plays in the same one\n"
                   "  --opening <file>            What each match starts with, as the editor that wrote the file\n"
                   "                              had it (its open scenes)\n"
                   "  --max-connections <n>       Maximum concurrent player connections\n"
                   "  --tick-rate <n>             Ticks per second its matches run at (1..1000), instead of the\n"
                   "                              rate the server was built with\n"
                   "  --timeout <n>               Seconds of silence before a player is dropped (2..3600), instead of\n"
                   "                              what the server was built with\n"
                   "  --authenticator <command>   The program that checks who can join, instead of the one the\n"
                   "                              server was built with (<server>.authenticator beside it)\n"
                   "  --anonymous                 Allow unauthenticated match create and join\n"
                   "  --udp-only                  Direct UDP only (no PurrLay room signaling)\n"
                   "  --local                     Take players on this machine alone (with --udp-only)\n"
                   "  --parent <pid>              Stop when that program does\n"
                   "  --while <file>              Stop when that file is deleted\n"
                   "  --frames <n>                Stop after n server loop updates, even when idle\n"
                   "                              Match ticks advance independently. Required with PURR_HIDDEN=1\n"
                   "  --record-matches <folder>   Record each match to a folder\n"
                   "  --replay-match <file>       Replay a recorded match file and exit\n"
                   "  --shards <n>                Initial shard count (sharded games only)\n"
                   "  --shard-width <n>           Shard region width (sharded games only)\n"
                   "  --shard-most <n>            Max entities per shard before splitting\n"
                   "  --shard-journal <folder>    Shard journal directory\n"
                   "  --shard-verify              Verify shard journal and exit\n"
                   "  --shard-seal                Seal shard journal for this build and exit\n"
                   "  --shard-upgrade             Migrate shard journal to this build\n"
                   "  -h, --help                  Show this help and exit\n",
                   desc->argc > 0 && desc->argv[0] ? desc->argv[0] : "server");
            return 0;
        } else if (strcmp(a, "--anonymous") == 0) {
            host.allow_anonymous_create = host.allow_anonymous_join = true;
        } else if (strcmp(a, "--udp-only") == 0) udp_only = true;
        else if (strcmp(a, "--local") == 0) here = true;
        else if (strcmp(a, "--one-match") == 0) host.one_match = true;
        else if (strcmp(a, "--opening") == 0 && i + 1 < desc->argc && desc->argv[i + 1][0]) opening = desc->argv[++i];
        else if (strcmp(a, "--while") == 0 && i + 1 < desc->argc && desc->argv[i + 1][0]) while_file = desc->argv[++i];
        else if (strcmp(a, "--shard-verify") == 0) verify = true;
        else if (strcmp(a, "--shard-seal") == 0) seal = true;
        else if (strcmp(a, "--shard-upgrade") == 0) upgrade = true;
        else if (strcmp(a, "--authenticator") == 0 && i + 1 < desc->argc && desc->argv[i + 1][0]) command = desc->argv[++i];
        else if (strcmp(a, "--shard-journal") == 0 && i + 1 < desc->argc && desc->argv[i + 1][0]) journal = desc->argv[++i];
        else if (strcmp(a, "--record-matches") == 0 && i + 1 < desc->argc && desc->argv[i + 1][0]) record = desc->argv[++i];
        else if (strcmp(a, "--replay-match") == 0 && i + 1 < desc->argc && desc->argv[i + 1][0]) replay = desc->argv[++i];
        else {
            uint32_t value;
            const uint32_t most = strcmp(a, "--port") == 0 ? 65535u
                                : strcmp(a, "--max-matches") == 0 ? 4096u
                                : strcmp(a, "--max-connections") == 0 ? PURR_PLAYERS_MOST
                                : strcmp(a, "--tick-rate") == 0 ? PURR_TICK_RATE_MOST
                                : strcmp(a, "--timeout") == 0 ? PURR_TIMEOUT_MOST
                                : strcmp(a, "--frames") == 0 ? 1000000000u
                                : strcmp(a, "--parent") == 0 ? UINT32_MAX
                                : strcmp(a, "--shards") == 0 ? 256u
                                : strcmp(a, "--shard-width") == 0 || strcmp(a, "--shard-most") == 0 ? 2000000000u : 0u;
            if (!most || i + 1 >= desc->argc || !serve_number(desc->argv[++i], most, &value) || !value
                || (strcmp(a, "--timeout") == 0 && value < PURR_TIMEOUT_LEAST)) {
                fprintf(stderr, "purr: invalid server option %s; use --port, --max-matches, --max-connections, --tick-rate, --timeout, "
                                "--authenticator <command>, --anonymous, --udp-only, --local, --one-match, --opening <file>, --parent <pid>, --while <file>, "
                                "--frames, --record-matches <folder>, --replay-match <file>, or "
                                "for a sharded game --shards, --shard-width, "
                                "--shard-most and --shard-journal <folder>, with --shard-verify, --shard-seal or "
                                "--shard-upgrade\n", a);
                return 2;
            }
            if (strcmp(a, "--port") == 0) port = value;
            else if (strcmp(a, "--max-matches") == 0) host.max_matches = value;
            else if (strcmp(a, "--max-connections") == 0) host.max_connections = value;
            else if (strcmp(a, "--tick-rate") == 0) host.tick_rate = value;
            else if (strcmp(a, "--timeout") == 0) host.timeout = value;
            else if (strcmp(a, "--shards") == 0) regions = value;
            else if (strcmp(a, "--shard-width") == 0) shard_width = value;
            else if (strcmp(a, "--shard-most") == 0) shard_most = value;
            else if (strcmp(a, "--parent") == 0) parent = value;
            else frames = value;
        }
    }
    if ((regions > 1u || shard_width || shard_most || journal) && !desc->game->shards) {
        fputs("purr: --shards, --shard-width, --shard-most and --shard-journal only work in a sharded game, with "
              "'settings { shards = true; }'\n", stderr);
        return 2;
    }
    if ((verify || seal || upgrade) && !journal) {
        fputs("purr: --shard-verify, --shard-seal and --shard-upgrade need --shard-journal <folder>\n", stderr);
        return 2;
    }
    if (seal && (verify || upgrade)) {
        fputs("purr: --shard-seal doesn't work with --shard-verify or --shard-upgrade; run them separately\n", stderr);
        return 2;
    }
    if (replay && (record || journal || frames)) {
        fputs("purr: --replay-match doesn't work with --record-matches, --shard-journal or --frames\n", stderr);
        return 2;
    }
    if (record && desc->game->shards) {
        fputs("purr: --record-matches doesn't work in a sharded game; use --shard-journal <folder>\n", stderr);
        return 2;
    }
    if (here && !udp_only) {
        fputs("purr: --local needs --udp-only: a server with a room on the relay is reached from anywhere\n", stderr);
        return 2;
    }
    if (opening && desc->game->shards) {
        fputs("purr: --opening doesn't work in a sharded game, whose players all join one world\n", stderr);
        return 2;
    }
    if (replay) { // No server, no port, no admission: the game's assets, then its ticks
        if (!serve_load(desc)) return 1;
        const int replayed = serve_replay(desc, replay);
        purr_pack_unload();
        return replayed;
    }
    if (purr_hidden() && !frames && !verify && !seal) {
        fputs("purr: with PURR_HIDDEN set, the server needs --frames <n> to end it\n", stderr);
        return 2;
    }
    if (desc->entry) desc->entry(&host);
    if (opening) {
        if (host.start) {
            fputs("purr: --opening doesn't work with a start callback of the game's own (purr_server_entry), which says what each match starts with\n", stderr);
            return 2;
        }
        if (!serve_read_opening(desc->game, opening)) return 1;
        host.start = serve_open_with;
    }
    if (desc->main_is_local && (!host.start || opening)) {
        fputs("purr: Main is local; define purr_server_entry and select a match scene in its start callback\n", stderr);
        return 2;
    }
    char beside[4096] = "";
    if (command && host.allow_anonymous_create) {
        fputs("purr: use either --authenticator, which checks players, or --anonymous, which lets anyone in\n", stderr);
        return 2;
    }
    if (!command && !host.allow_anonymous_create && serve_beside(NULL, "authenticator", beside, sizeof beside)) {
        FILE *there = fopen(beside, "rb" PURR_OWN_FILE);
        if (there) fclose(there);
        else beside[0] = 0;
    }
    if (!command && !beside[0] && !host.authorize && !host.allow_anonymous_create && !host.allow_anonymous_join) {
        fputs("purr: choose who can join. Set the game's authenticator and build the server again, name the "
              "program that checks players with --authenticator \"<command>\", or let anyone in with --anonymous\n", stderr);
        return 2;
    }
    if (!serve_load(desc)) return 1;
    host.jobs = purr_platform_jobs();
    serve_recorder recorder = {.game = desc->game, .folder = record, .run = purr_platform_entropy()};
    if (record) {
        if (!purr_recording_folder(record)) {
            fprintf(stderr, "purr: --record-matches: can't create the folder %s\n", record);
            purr_pack_unload();
            return 1;
        }
        host.record_user = &recorder;
        host.record_begin = serve_record_begin;
        host.record_tick = serve_record_tick;
        host.record_end = serve_record_end;
    }
    // A sharded world's shape, for a new one: a world gone on with has its checkpoint's
    const double shard_wide = shard_width ? (double)shard_width : desc->game->shards ? 16.0 * desc->game->shards->range : 0.0;
    const double shard_half = 0.5 * shard_wide * (double)regions;
    if (verify) {
        const purr_shards_desc d = {.game = desc->game, .tick_rate = host.tick_rate, .world = {{-shard_half, -shard_half, -shard_half},
                                                                  {shard_half, shard_half, shard_half}},
                                    .split = {regions, 1u, 1u}, .most_entities = shard_most, .jobs = host.jobs};
        const int verified = serve_verify(desc, journal, upgrade, d);
        purr_pack_unload();
        return verified;
    }
    const char *why = journal && !seal ? serve_make_folder(journal) : NULL; // One to seal has a world in it already
    if (why) {
        fprintf(stderr, "purr: --shard-journal: can't create the folder %s: %s\n", journal, why);
        purr_pack_unload();
        return 1;
    }
    // What its matches save (Storage.Save in match code) is kept in the game's own folder, as a player's saves are:
    // its appId's, or for a game with none, dev.purrnet.<its name>, the name its player build goes by (the pack's, less
    // the "-server" a server's has). Only for a game that uses the store: the provider makes its folders at once.
    // (A build that first says Storage in a reload keeps nothing until the server starts again.)
    if (!host.io && desc->game->stored) {
        char fallback[256];
        const char *id = desc->game->app_id;
        if (!id) {
            size_t n = strlen(desc->pack_name);
            if (n > 7u && strcmp(desc->pack_name + n - 7u, "-server") == 0) n -= 7u;
            snprintf(fallback, sizeof fallback, "dev.purrnet.%.*s", (int)(n < 200u ? n : 200u), desc->pack_name);
            for (char *p = fallback; *p; ++p)
                if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '.')) *p = '_';
            id = fallback;
        }
        // A world with a journal keeps its store in the journal's folder: the folder is all of the world, to copy,
        // back up and put back as one
        char store[4096];
        if (journal) serve_path(store, sizeof store, journal, "store");
        host.io = purr_platform_io_init(id, journal ? store : NULL);
    }
    // A hidden run (a test) listens on this machine alone: no port opens to the network, and the firewall asks nothing
    if (!(udp_only ? (here || purr_hidden() ? purr_platform_udp_open_local((uint16_t)port, &host.transport)
                                            : purr_platform_udp_open((uint16_t)port, &host.transport))
                   : purr_platform_host_open(NULL, (uint16_t)port, &host.transport))) {
        fprintf(stderr, "purr: cannot listen on server port %u\n", (unsigned)port);
        purr_pack_unload();
        return 1;
    }
    purr_gate *gate = NULL;
    authenticator *checker = NULL;
    if (command || beside[0]) {
        gate = purr_gate_create(host.transport, true, (purr_address){0}, (double)purr_time_now_ns() * 1e-9);
        if (gate) host.transport = purr_gate_transport(gate);
        checker = gate ? authenticator_start(command, beside) : NULL;
        if (!checker) {
            host.transport.close(host.transport.self);
            purr_gate_destroy(gate);
            purr_pack_unload();
            return 1;
        }
        host.identity_user = gate;
        host.identity = purr_gate_identity;
    }
    purr_hosting *h = purr_hosting_create(&host, (double)purr_time_now_ns() * 1e-9);
    if (!h) {
        host.transport.close(host.transport.self);
        authenticator_stop(checker);
        purr_gate_destroy(gate);
        purr_pack_unload();
        return 1;
    }
    // A sharded game's server runs one world, each of its shards a match, and
    // a player asking for match 0 joins it at its root
    purr_shards *world = NULL;
    serve_world kept = {.host = h, .folder = journal};
    if (desc->game->shards) {
        purr_shards_desc shards = {.game = desc->game, .tick_rate = host.tick_rate, .world = {{-shard_half, -shard_half, -shard_half},
                                                                 {shard_half, shard_half, shard_half}},
                                   .split = {regions, 1u, 1u}, .most_entities = shard_most,
                                   .seed = (uint32_t)purr_platform_entropy() & 0x7FFFFFFFu, .jobs = host.jobs,
                                   .io = host.io, // Where a recovery writes again what its ticks saved
                                   .world_id = {purr_platform_entropy(), purr_platform_entropy()},
                                   .host_start = serve_world_start, .host_stop = serve_world_stop, .user = &kept};
        const double now = (double)purr_time_now_ns() * 1e-9;
        uint32_t checkpoint_size = 0;
        uint8_t *checkpoint = NULL;
        serve_found found = SERVE_NO_WORLD;
        purr_shard_checkpoint_id id = {0};
        if (journal) {
            shards.journal = serve_record;
            shards.flush = serve_flush;
            shards.checkpoint = serve_checkpoint;
            // Nothing in the folder changes until all of it has been read: a checkpoint or a log that's
            // there and can't be read ends the start, rather than a new world or one short of its ticks;
            // and so does a world another build kept
            found = serve_open(&kept, desc->game, upgrade, &checkpoint, &checkpoint_size, &id);
            if (found == SERVE_NO_WORLD && seal) {
                fprintf(stderr, "purr: %s has no world to seal\n", journal);
                found = SERVE_REFUSED;
            }
            if (found == SERVE_UPGRADES) {
                // The world as its build left it stays beside the one this build makes of it, by that build's name
                char name[64] = "checkpoint.";
                serve_hex(name + 11u, id.simulation, 8u);
                if (!serve_write(journal, name, checkpoint, checkpoint_size)) {
                    fprintf(stderr, "purr: cannot back up the sealed world to %s/%s, so nothing was changed\n", journal, name);
                    found = SERVE_REFUSED;
                } else {
                    fprintf(stderr, "purr: backed up the sealed world to %s/%s, for the build that sealed it\n", journal, name);
                }
            }
            if (found != SERVE_REFUSED && found != SERVE_NO_WORLD)
                world = serve_world_from(&kept, &shards, found, checkpoint, checkpoint_size, now);
            serve_forget_read(&kept);
            free(checkpoint);
            if (found == SERVE_REFUSED || (found != SERVE_NO_WORLD && !world)) {
                free(kept.left);
                purr_hosting_destroy(h);
                authenticator_stop(checker);
                purr_gate_destroy(gate);
                purr_pack_unload();
                return 1;
            }
        }
        if (!world) {
            world = purr_shards_create(&shards, now);
            if (!world) {
                fputs("purr: can't start the sharded world; raise --max-matches to at least the number of shards\n", stderr);
                purr_hosting_destroy(h);
                authenticator_stop(checker);
                purr_gate_destroy(gate);
                purr_pack_unload();
                return 1;
            }
            fprintf(stderr, "purr: sharded world of %u region%s; players join match 0\n", (unsigned)regions, regions == 1u ? "" : "s");
        }
        if (journal) {
            // A checkpoint of it at once. A new world's, so a server that ends before its next one has a world
            // to go on from, with what its start saved in the store first; one gone on with, so no record goes
            // after one a crash cut short; one taken up from another build, so the folder is this build's.
            uint32_t size = 0;
            uint8_t *saved = purr_shards_settle(world) ? purr_shards_save(world, &size) : NULL;
            if (!saved) {
                fprintf(stderr, "purr: couldn't save the world's data in %s/store; stopping\n", journal);
                exit(1);
            }
            serve_checkpoint(&kept, saved, size);
            free(saved);
            // That's the world's first: the orchestrator makes none of its own after the first ticks, so they and
            // what they saved stay in the journal until its next change or a minute on
            purr_shards_kept(world);
            if (found == SERVE_GOES_ON) fprintf(stderr, "purr: the sharded world continues from its journal in %s\n", journal);
            if (found == SERVE_UPGRADES) fprintf(stderr, "purr: upgraded the sharded world in %s to this build\n", journal);
        }
    }
    serve_stopped = 0;
    if (parent) serve_watch_parent(parent);
    void (*previous_int)(int) = signal(SIGINT, serve_stop);
    void (*previous_term)(int) = signal(SIGTERM, serve_stop);
    fprintf(stderr, "purr: dedicated server listening on port %u\n", (unsigned)port);
    if (host.ready) host.ready(host.user, h);
#ifdef _WIN32
    // A per-process timer avoids Sleep(1)'s coarse system timer resolution,
    // without changing the global multimedia timer settings.
    HANDLE timer = CreateWaitableTimerExW(NULL, NULL, 2u, TIMER_ALL_ACCESS);
#endif
    uint32_t update = 0;
    char shown[PURR_ROOM_CODE_LENGTH + 1] = {0};
    while (!seal && !serve_stopped && (!frames || update++ < frames)) {
        const double now = (double)purr_time_now_ns() * 1e-9;
        if ((parent && serve_parent_gone()) || (while_file && !serve_goes_on(while_file, now))) break;
        if (host.poll) host.poll(host.user, h, now);
        if (checker) {
            purr_gate_update(gate, now);
            authenticator_update(checker, gate, now);
        }
        purr_hosting_update(h, now);
        if (world) purr_shards_update(world, now); // What the shards' ticks sent each other, and their ghosts
        if (!udp_only) {
            char room[PURR_ROOM_CODE_LENGTH + 1] = {0};
            purr_platform_room_code(room, sizeof room);
            if (*room && strcmp(shown, room) != 0) {
                memcpy(shown, room, sizeof shown);
                fprintf(stderr, "purr: server room %s; join %s/0 to request a match\n", room, room);
            }
        }
#ifdef _WIN32
        const LARGE_INTEGER due = {.QuadPart = -10000};
        if (timer && SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE)) WaitForSingleObject(timer, INFINITE);
        else Sleep(1);
#else
        const struct timespec pause = {.tv_nsec = 1000000};
        nanosleep(&pause, NULL);
#endif
    }
#ifdef _WIN32
    if (timer) CloseHandle(timer);
#endif
    if (previous_int != SIG_ERR) signal(SIGINT, previous_int);
    if (previous_term != SIG_ERR) signal(SIGTERM, previous_term);
    // A world with a journal is sealed as its server stops: a checkpoint with nothing on its way between shards,
    // nothing waiting on a border and nothing owed to the store, and no log after it. It's what another build
    // takes up (--shard-upgrade). A world that doesn't come to rest in two seconds keeps its journal instead.
    bool sealed = false;
    if (world && journal) {
        const uint64_t until = purr_time_now_ns() + UINT64_C(2000000000);
        for (;;) {
            uint32_t size = 0;
            uint8_t *saved = purr_shards_seal(world, &size);
            if (saved) {
                serve_checkpoint(&kept, saved, size);
                free(saved);
                sealed = true;
                break;
            }
            if (purr_time_now_ns() >= until) break;
            const double now = (double)purr_time_now_ns() * 1e-9;
            purr_hosting_update(h, now);
            purr_shards_update(world, now);
            serve_nap();
        }
        fprintf(stderr, sealed ? "purr: the sharded world is sealed in %s\n"
                               : "purr: couldn't seal the sharded world; its journal in %s is kept, and this build can "
                                 "continue from it\n", journal);
    }
    purr_shards_destroy(world); // Its matches, before their host
    for (uint32_t i = 0; i < kept.log_room; i++) {
        if (kept.logs[i]) fclose(kept.logs[i]);
    }
    free(kept.logs);
    free(kept.left);
    purr_hosting_destroy(h); // Its matches' recordings end with it
    authenticator_stop(checker);
    purr_gate_destroy(gate);
    if (record) {
        fprintf(stderr, "purr: %u match%s recorded in %s: %llu ticks, %llu bytes%s\n", (unsigned)recorder.matches,
                recorder.matches == 1u ? "" : "es", record, (unsigned long long)recorder.ticks,
                (unsigned long long)recorder.bytes, recorder.failed ? ", some unfinished (see above)" : "");
    }
    purr_pack_unload();
    return seal && !sealed ? 1 : 0;
}
#endif
