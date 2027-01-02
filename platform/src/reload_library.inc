// Loading the game's libraries and carrying its state over to a new build:
// purr run's host (reload.c) and another program's (embed.c), each with the
// standard host's state of its own (purr/host.h), which this works on.

#include <stdarg.h>
#ifdef _WIN32
#include <windows.h> // GetCurrentProcessId
#else
#include <errno.h>
#include <time.h> // nanosleep
#include <unistd.h> // getpid
#endif

#include "own_file.h"

static const char *plural(const uint32_t n)
{
    return n == 1 ? "" : "s";
}

// What a new build taking over did, in a line: to stdout, where purr run's terminal shows it, and to a host that
// shows what's said itself (purr/embed.h, for the program it's inside of: Unity's Console). `over`: the game
// started over, and the line says why. Unset, stdout alone.
static void (*reload_heard)(const char *text, bool over);

static void reload_say(bool over, const char *format, ...) __attribute__((format(printf, 2, 3)));

static void reload_say(const bool over, const char *format, ...)
{
    char line[1024];
    va_list values;
    va_start(values, format);
    vsnprintf(line, sizeof line, format, values);
    va_end(values);
    printf("%s\n", line);
    if (reload_heard) reload_heard(line, over);
}

// What a developer is told of a build that waits, where a host shows what's said itself. Unset, stderr.
static void (*reload_notice)(const char *text);
// A build that can't go into the match of a room, with why: true where the host tells its developer
static bool (*reload_refused)(const char *why);

// What carrying a game over to a new build did, after "purr: reloaded".
// `local` and `match` are what carrying each over did (a sharded match's: its first world's).
static void say_carried(const purr_layout *from, const purr_layout *to, const purr_migration *local, const purr_migration *match)
{
    const uint32_t reset = purr_layout_fields_reset(from, to) + local->fields_reset + match->fields_reset;
    const uint32_t dropped = local->entities_dropped + match->entities_dropped;
    const uint32_t tasks = local->tasks_dropped + match->tasks_dropped, commands = local->commands_dropped;
    char parts[5][288] = {{0}, {0}, {0}, {0}, {0}};
    const char *gone = match->gone_named[0] ? match->gone_named : local->gone_named;
    if (gone[0]) snprintf(parts[4], sizeof parts[4], "; gone from this build, so not shown: %s", gone);
    if (commands) {
        snprintf(parts[3], sizeof parts[3], "; %u command%s waiting to be sent dropped", (unsigned)commands, plural(commands));
    }
    if (reset) snprintf(parts[0], sizeof parts[0], "; %u field%s reset", (unsigned)reset, plural(reset));
    if (dropped) snprintf(parts[1], sizeof parts[1], "; %u entit%s dropped", (unsigned)dropped, dropped == 1 ? "y" : "ies");
    if (tasks) {
        // Whose they were, the local world's functions before the match's: a task goes on only in the code it waits
        // in, with the frame it kept, so one whose function, a function it awaits, or a type it keeps a value of
        // across a wait is not the new build's is not carried over
        const bool both = local->tasks_named[0] && match->tasks_named[0];
        snprintf(parts[2], sizeof parts[2], "; %u waiting task%s of %s%s%s dropped, as the code %s in or what %s across a wait changed",
                 (unsigned)tasks, plural(tasks), local->tasks_named, both ? ", " : "", match->tasks_named,
                 tasks == 1 ? "it waits" : "they wait", tasks == 1 ? "it keeps" : "they keep");
    }
    reload_say(false, "purr: reloaded, and carried the game over to its new data layout%s%s%s%s%s", parts[0], parts[1], parts[2],
               parts[3], parts[4]);
}

// A world, or local state, carried over to a new build's layout from its bytes
// (purr_world_pack, purr_local_pack): made in `to`, zeroed, by the new build's
// `unpack`. False, with `done->failed` saying why, if it can't be. `match`: for local state, the bytes of the match it was
// shown with, or NULL (purr_migrate_local).
static bool carry_bytes(const purr_layout *old, const purr_layout_world *old_world, const void *bytes,
                        const uint32_t size, const purr_layout *now, const purr_layout_world *now_world,
                        bool (*unpack)(void *, const uint8_t *, uint32_t), void *to, const void *match, const uint32_t match_size,
                        purr_migration *done)
{
    void *carried = NULL;
    uint32_t carried_size = 0;
    bool ok = now_world == &now->local
                  ? purr_migrate_local(old, bytes, size, match, match_size, now, &carried, &carried_size, done)
                  : purr_migrate_world(old, old_world, bytes, size, now, now_world, &carried, &carried_size, done);
    if (ok && !unpack(to, carried, carried_size)) {
        snprintf(done->failed, sizeof done->failed, "the new build couldn't take what was carried over");
        ok = false;
    }
    free(carried);
    return ok;
}

#if !defined(__wasm__)

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#define LIBRARY_SUFFIX ".dll"
#else
#include <dirent.h>
#include <dlfcn.h>
#include <sys/stat.h>
#ifdef __APPLE__
#define LIBRARY_SUFFIX ".dylib"
#else
#define LIBRARY_SUFFIX ".so"
#endif
#endif

typedef const purr_host_game *(*library_fn)(void);

// Why the system refused a file, right after it did
static unsigned long file_error(void)
{
#ifdef _WIN32
    return (unsigned long)GetLastError();
#else
    return (unsigned long)errno;
#endif
}

// ...in words, with its number
static void file_error_text(const unsigned long error, char *out, const size_t size)
{
#ifdef _WIN32
    const char *why = NULL;
    switch (error) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND: why = "it isn't there"; break;
    case ERROR_ACCESS_DENIED: why = "Windows denied access to it"; break;
    case ERROR_SHARING_VIOLATION:
    case ERROR_LOCK_VIOLATION: why = "another program has it open"; break;
    case ERROR_HANDLE_DISK_FULL:
    case ERROR_DISK_FULL: why = "the disk is full"; break;
    case ERROR_VIRUS_INFECTED:
    case ERROR_VIRUS_DELETED: why = "the antivirus blocked it"; break;
    default: break;
    }
    if (why) snprintf(out, size, "%s (Windows error %lu)", why, error);
    else snprintf(out, size, "Windows error %lu", error);
#else
    snprintf(out, size, "%s", strerror((int)error));
#endif
}

#ifdef _WIN32

static bool file_exists(const char *path)
{
    wchar_t wide[PURR_OWN_PATH];
    return purr_own_path(path, wide) && GetFileAttributesW(wide) != INVALID_FILE_ATTRIBUTES;
}

static void *library_open(const char *path)
{
    wchar_t native[PURR_OWN_PATH];
    if (!purr_own_path(path, native)) return NULL;
    for (wchar_t *c = native; *c; c++) {
        if (*c == L'/') *c = L'\\'; // LoadLibrary wants backslashes
    }
    return (void *)LoadLibraryW(native);
}

static library_fn library_find(void *library, const char *name)
{
    const FARPROC found = GetProcAddress((HMODULE)library, name);
    library_fn fn = NULL;
    if (found) memcpy(&fn, &found, sizeof fn);
    return fn;
}

static void library_close(void *library)
{
    FreeLibrary((HMODULE)library);
}

static void library_error(char *out, const size_t size)
{
    file_error_text((unsigned long)GetLastError(), out, size);
}

// Whether that was another program having it open, which it lets go of
static bool library_held(void)
{
    const DWORD why = GetLastError();
    return why == ERROR_SHARING_VIOLATION || why == ERROR_LOCK_VIOLATION || why == ERROR_ACCESS_DENIED;
}

#else

static bool file_exists(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0;
}

static void *library_open(const char *path)
{
    return dlopen(path, RTLD_NOW | RTLD_LOCAL);
}

static library_fn library_find(void *library, const char *name)
{
    void *found = dlsym(library, name);
    library_fn fn = NULL;
    if (found) memcpy(&fn, &found, sizeof fn);
    return fn;
}

static void library_close(void *library)
{
    dlclose(library);
}

static void library_error(char *out, const size_t size)
{
    const char *error = dlerror();
    snprintf(out, size, "%s", error ? error : "unknown error");
}

static bool library_held(void)
{
    return false; // Loaded whoever else has it open
}

#endif

static struct {
    const char *dir;
    uint32_t running;  // The build running: game-<running>
    uint32_t loaded;   // The build successfully loaded (a newer one may have failed)
    uint32_t pack;     // The pack loaded: pack-<pack>, 0 for none
    uint32_t waiting_pack; // ...and in a Consensus room the one the build that waits was made with
    void *library;     // ...and its library
    char loaded_file[4096]; // This process's copy of `loaded`, which `library` is: in `dir`, or the one before it
                            // (purr_embed_edits_take)
    float since_check; // Seconds since `dir` was last looked at
    float dropped_for; // Seconds since the match ended without this machine leaving it
    bool r_held;
    bool r_down; // A tap already seen but still pending the game's next input sample
    bool restart_requested;
    // A new build waiting to take over until the match can change build: a
    // sharded one's shards change together, when nothing is on its way
    // between them (purr_session_can_reload)
    const purr_host_game *waiting;
    void *waiting_library;
    uint32_t waiting_build;
    char waiting_file[4096]; // ...and its copy
    uint64_t waiting_since; // purr_time_now_ns
    // ...or, in a Consensus room, until everyone there has the same code ready (take_in_room)
    enum { ROOM_NEW, ROOM_OFFERED, ROOM_REFUSED } waiting_room; // The others are told of it, or it can't go in there
    bool waiting_unwanted;    // The host turned to other builds: it goes, unless the room agrees on it first
    bool room_said;           // Its developer was told whom it waits for...
    uint64_t room_wait_since; // ...once this long (purr_time_now_ns), 0 while it waits for nobody
    uint32_t held;       // A new build that couldn't be read or loaded when it came, looked at again (HELD_NS)
    uint64_t held_since; // purr_time_now_ns
    char held_file[4096]; // ...and its copy, where that was made: it's what is loaded then
} reload;

// What a host keeps of the running build's own (purr/embed.h's time travel:
// its worlds, its local state), told before `next` takes over from `old`, or a
// full reload (`next` NULL) starts over: while `old`'s code is still there to
// let go of them. NULL: nothing.
static void (*reload_before)(const purr_host_game *old, const purr_host_game *next);

// Whether a match's network (purr/network.h) is code that stays when a build goes: the host program's own
// (purr/embed.h's supplied network), whose transports nothing of the old build made. A match on it goes on across
// a new build as one in Purr's rooms does: its session, its transport and who is connected stay where they are.
// NULL: none is, and a match on a network is on its build's own.
static bool (*reload_network_stays)(const purr_network *network);

static void library_path(const uint32_t build, char *out, const size_t size)
{
    snprintf(out, size, "%s/game-%u" LIBRARY_SUFFIX, reload.dir, (unsigned)build);
}

// This process's copy of a build: by its process too, as several processes of one game run from the same folder
// (an engine's second instance, a test of two machines) and each keeps the copy it has open, which on Windows
// another can't write over and elsewhere mustn't. `other`: 0, or 2 and on for another name where that one is taken
static void loaded_path(const char *dir, const uint32_t build, const uint32_t other, char *out, const size_t size)
{
#ifdef _WIN32
    const unsigned long process = (unsigned long)GetCurrentProcessId();
#else
    const unsigned long process = (unsigned long)getpid();
#endif
    if (other) snprintf(out, size, "%s/loaded-%u-%lu-%u" LIBRARY_SUFFIX, dir, (unsigned)build, process, (unsigned)other);
    else snprintf(out, size, "%s/loaded-%u-%lu" LIBRARY_SUFFIX, dir, (unsigned)build, process);
}

static void pack_path(const uint32_t n, char *out, const size_t size)
{
    snprintf(out, size, "%s/pack-%u", reload.dir, (unsigned)n);
}

// The highest n of a file `<prefix><n><suffix>` in `dir`, or 0 for none.
static uint32_t newest(const char *dir, const char *prefix, const char *suffix)
{
    uint32_t most = 0;
    const size_t prefix_size = strlen(prefix), suffix_size = strlen(suffix);
#ifdef _WIN32
    char pattern[4096];
    snprintf(pattern, sizeof pattern, "%s/%s*", dir, prefix);
    wchar_t wide[PURR_OWN_PATH];
    WIN32_FIND_DATAW found;
    const HANDLE find = purr_own_path(pattern, wide) ? FindFirstFileW(wide, &found) : INVALID_HANDLE_VALUE;
    if (find == INVALID_HANDLE_VALUE) return 0;
    do {
        char name[3 * MAX_PATH];
        if (!WideCharToMultiByte(CP_UTF8, 0, found.cFileName, -1, name, sizeof name, NULL, NULL)) continue;
#else
    DIR *d = opendir(dir);
    if (!d) return 0;
    for (const struct dirent *entry; (entry = readdir(d)) != NULL;) {
        const char *name = entry->d_name;
#endif
        const size_t size = strlen(name);
        if (size <= prefix_size + suffix_size || strncmp(name, prefix, prefix_size) != 0
            || strcmp(name + size - suffix_size, suffix) != 0) continue;
        uint64_t n = 0;
        size_t i = prefix_size;
        for (; i < size - suffix_size && name[i] >= '0' && name[i] <= '9' && n <= UINT32_MAX; i++) n = n * 10u + (uint64_t)(name[i] - '0');
        if (i == size - suffix_size && n > most && n <= UINT32_MAX) most = (uint32_t)n;
#ifdef _WIN32
    } while (FindNextFileW(find, &found));
    FindClose(find);
#else
    }
    closedir(d);
#endif
    return most;
}

static uint32_t newest_build(void)
{
    return newest(reload.dir, "game-", LIBRARY_SUFFIX);
}

// The newest pack purr wrote in the run's folder, or the one loaded: purr writes one with each build, and again when a
// file an asset names changes, so a saved file is in the running game at once.
static uint32_t newest_pack(void)
{
    const uint32_t found = newest(reload.dir, "pack-", "");
    return found > reload.pack ? found : reload.pack;
}

static void take_pack(const uint32_t pack)
{
    if (pack == reload.pack) return;
    char path[4096];
    reload.pack = pack;
    pack_path(pack, path, sizeof path);
    size_t size = 0;
    uint8_t *bytes = purr_platform_read_counted(path, &size, NULL);
    if (bytes) purr_run_assets_from(bytes, size);
}

// A Consensus room is entered, or played in: everything of the simulation changes there on every machine at one tick
static bool in_room(void)
{
    return purr_run_consensus_room != CONSENSUS_OUT || (purr_run_session && purr_session_hostless(purr_run_session));
}

static void check_pack(void)
{
    if (!in_room()) take_pack(newest_pack());
}

typedef enum kept_copy { COPY_MADE, COPY_UNREAD, COPY_UNWRITTEN } kept_copy;

// The CLI keeps only two published builds. The active library's own copy
// stays available for a full reload even if newer builds fail to load.
// Copies `from`, build `build`, to a name of this process's in reload.dir, said in `to`. A copy an earlier game of
// this process left can be loaded or held still, and is left alone: this one takes the next name. `error`: why not.
#define COPY_NAMES 16u

static kept_copy keep_library(const char *from, const uint32_t build, char *to, const size_t size, unsigned long *error)
{
    FILE *source = purr_own_file_open(from, "rb");
    if (!source) {
        *error = file_error();
        return COPY_UNREAD;
    }
    FILE *target = NULL;
    for (uint32_t other = 0; !target && other <= COPY_NAMES; other += other ? 1u : 2u) {
        loaded_path(reload.dir, build, other, to, size);
        // The one that runs, and the one that waits to, are read again by a full reload
        if (strcmp(to, reload.loaded_file) == 0 || strcmp(to, reload.waiting_file) == 0) continue;
        purr_own_file_remove(to); // Never written over: elsewhere than on Windows one still loaded would change under its code
        target = purr_own_file_open(to, "wb");
        if (!target) *error = file_error();
    }
    if (!target) {
        fclose(source);
        return COPY_UNWRITTEN;
    }
    kept_copy made = COPY_MADE;
    uint8_t bytes[16384];
    size_t n;
    while (made == COPY_MADE && (n = fread(bytes, 1, sizeof bytes, source)) != 0) {
        if (fwrite(bytes, 1, n, target) == n) continue;
        *error = file_error();
        made = COPY_UNWRITTEN;
    }
    if (made == COPY_MADE && ferror(source)) {
        *error = file_error();
        made = COPY_UNREAD;
    }
    if (fclose(target) != 0 && made == COPY_MADE) {
        *error = file_error();
        made = COPY_UNWRITTEN;
    }
    fclose(source);
    if (made != COPY_MADE) purr_own_file_remove(to);
    return made;
}

// Where a host that shows what's said itself takes it (purr/embed.h, for the program it's inside of): the Debug.Log
// lines and errors of each library it loads (purr/debug.h's kinds), and what goes wrong loading one. Unset, both go
// to stderr alone.
static void (*library_heard)(int kind, const char *text, const char *file, int line);
static void (*library_problem)(const char *text);
// Which purr built the host, as it says (purr_run_desc.made_by, purr_embed_made_by): the libraries it loads say the
// same (PURR_HOST_LIBRARY_MADE_BY). NULL takes any
static const char *library_made_by;

// A line about a library that didn't load: to stderr, and to the host's own listener
static void library_say(const char *format, ...) __attribute__((format(printf, 1, 2)));

static void library_say(const char *format, ...)
{
    char line[4608];
    va_list values;
    va_start(values, format);
    vsnprintf(line, sizeof line, format, values);
    va_end(values);
    fprintf(stderr, "%s\n", line);
    if (library_problem) library_problem(line);
}

// `build`, loaded from its copy `file`, is the one that runs
static void ran(const uint32_t build, const char *file)
{
    reload.loaded = build;
    snprintf(reload.loaded_file, sizeof reload.loaded_file, "%s", file);
}

// How long a build that can't be read, or its copy that can't be loaded, is looked at again before that is said: an
// antivirus reads a new library first, and holds it meanwhile
#define HELD_NS 2000000000ull

// The copy of a build that is no longer waited for
static void drop_held(void)
{
    if (reload.held_file[0]) purr_own_file_remove(reload.held_file);
    reload.held_file[0] = '\0';
    reload.held = 0u;
}

// Loads a build: its game, or NULL after saying why. A new build first
// gets its own copy, said in `path` (4096 bytes); a full reload reopens that copy.
// `held`, for a new build: set, with nothing said, where another program has it or its copy open. NULL: that is said
// too.
static const purr_host_game *load(const uint32_t build, void **library, const bool fresh, char *path, bool *held)
{
    if (fresh && reload.held == build && reload.held_file[0]) { // One made again would be held again
        snprintf(path, 4096, "%s", reload.held_file);
        reload.held_file[0] = '\0';
    } else if (fresh) {
        char published[4096], why[256];
        library_path(build, published, sizeof published);
        unsigned long error = 0;
        const kept_copy made = keep_library(published, build, path, 4096, &error);
        if (made == COPY_UNREAD && held) {
            *held = true;
            return NULL;
        }
        file_error_text(error, why, sizeof why);
        if (made == COPY_UNREAD) {
            library_say("purr: can't read the game's build %s: %s. Delete that file and build the game again. If it comes "
                        "back, an antivirus may be holding the game's builds: look in its history, and allow this folder "
                        "in it",
                        published, why);
            return NULL;
        }
        if (made == COPY_UNWRITTEN) {
            library_say("purr: can't write %s, the copy of the game's build that runs: %s. Check that the disk has room and "
                        "that files can be written in that folder, then start the game again",
                        path, why);
            return NULL;
        }
    }
    void *opened = library_open(path);
    if (!opened) {
        char error[512];
        const bool in_use = fresh && library_held();
        library_error(error, sizeof error);
        if (in_use && held) {
            snprintf(reload.held_file, sizeof reload.held_file, "%s", path);
            *held = true;
            return NULL;
        }
        library_say("purr: can't load %s (%s)%s", path, error,
                    in_use ? ". It is the copy of the game's build that runs. Build the game again. If it comes back, an "
                             "antivirus may be holding the game's builds: look in its history, and allow this folder in it"
                           : "");
        if (fresh) purr_own_file_remove(path);
        return NULL;
    }
    const library_fn game = library_find(opened, PURR_HOST_LIBRARY);
    if (!game) {
        library_say("purr: %s isn't a game's library: it has no %s", path, PURR_HOST_LIBRARY);
        library_close(opened);
        if (fresh) purr_own_file_remove(path);
        return NULL;
    }
    // Built by this host's purr: its tables are laid out as the host reads them
    const library_fn found = library_find(opened, PURR_HOST_LIBRARY_SHAPE);
    uint64_t (*shape)(void) = NULL;
    memcpy(&shape, &found, sizeof shape); // A function of another type, found as any of the library's
    if (!shape || shape() != PURR_HOST_SHAPE) {
        library_say("purr: %s was built by another purr than the one running it, so it isn't loaded: start the game again, "
                    "so what runs it is this purr's too",
                    path);
        library_close(opened);
        if (fresh) purr_own_file_remove(path);
        return NULL;
    }
    // ...and by the very purr that built the host, where the host says which that is: another build of purr can lay
    // the same tables out alike and mean something else by them
    if (library_made_by) {
        const library_fn said = library_find(opened, PURR_HOST_LIBRARY_MADE_BY);
        const char *(*made_by)(void) = NULL;
        memcpy(&made_by, &said, sizeof made_by);
        const char *theirs = made_by ? made_by() : NULL;
        if (!theirs || strcmp(theirs, library_made_by) != 0) {
            char published[4096]; // The build as purr wrote it, which the copy that was opened is of
            library_path(build, published, sizeof published);
            library_say("purr: %s was built by purr %s, and what runs it by purr %s, so it isn't loaded: purr was "
                        "installed again, or another one took its place, since the game started. Stop the game and "
                        "start it again once purr has built it (in Unity: leave Play, wait for purr's build, and "
                        "enter Play again), so that one purr built both",
                        published, theirs ? theirs : "of before libraries said which (an older one)", library_made_by);
            library_close(opened);
            if (fresh) purr_own_file_remove(path);
            return NULL;
        }
    }
    *library = opened;
    const purr_host_game *loaded = game();
    // What it logs goes where the host's does (the program an embed is inside of): its engine copy is the one logging
    if (loaded && loaded->debug_log_to && library_heard) loaded->debug_log_to(library_heard);
    return loaded;
}

// The first build, what `which` says each time it's looked at: one that can't be read yet is waited for
static const purr_host_game *load_first(uint32_t (*which)(void))
{
    const uint64_t since = purr_time_now_ns();
    uint32_t build = 0u;
    for (;;) {
        const uint32_t found = which();
        if (found && found != build) { // (none: the one seen before went away, and is what can't be read)
            drop_held();
            reload.held = build = found;
        }
        const bool last = purr_time_now_ns() - since >= HELD_NS;
        char file[4096];
        bool held = false;
        const purr_host_game *game = load(build, &reload.library, true, file, last ? NULL : &held);
        if (game) {
            reload.running = build;
            ran(build, file);
        }
        if (!held) reload.held = 0u;
        if (game || !held) return game;
#ifdef _WIN32
        Sleep(50);
#else
        nanosleep(&(struct timespec){.tv_nsec = 50000000}, NULL);
#endif
    }
}

// The match's worlds, carried over for purr_session_migrate. The first one is
// the server's, or the client's when another machine runs it: what's said of
// the carrying over is about that one.
typedef struct match_carry {
    const purr_host_game *from;
    const purr_host_game *to;
    purr_migration first;
    purr_migration failed;
    int worlds;
} match_carry;

// A world's or local state's bytes, its size in `size`: NULL where there wasn't the memory
static uint8_t *packed(uint32_t (*pack)(const void *, uint8_t *, uint32_t), const void *from, uint32_t *size)
{
    *size = pack(from, NULL, 0);
    uint8_t *bytes = malloc(*size);
    if (bytes) pack(from, bytes, *size);
    return bytes;
}

// A world, or local state, of the old build, packed by `pack` and carried over
// to the new one's (see carry_bytes).
static bool carry_world(uint32_t (*pack)(const void *, uint8_t *, uint32_t), const void *from, const purr_layout *old,
                        const purr_layout_world *old_world, const purr_layout *now, const purr_layout_world *now_world,
                        bool (*unpack)(void *, const uint8_t *, uint32_t), void *to, const void *match, const uint32_t match_size,
                        purr_migration *done)
{
    *done = (purr_migration){0};
    uint32_t size;
    uint8_t *bytes = packed(pack, from, &size);
    if (!bytes) {
        snprintf(done->failed, sizeof done->failed, "there wasn't enough memory");
        return false;
    }
    const bool ok = carry_bytes(old, old_world, bytes, size, now, now_world, unpack, to, match, match_size, done);
    free(bytes);
    return ok;
}

static bool carry_match(void *user, const void *from, void *to)
{
    match_carry *m = user;
    purr_migration done;
    const bool ok = carry_world(m->from->game->pack_world, from, m->from->layout, &m->from->layout->match, m->to->layout,
                                &m->to->layout->match, m->to->game->unpack_world, to, NULL, 0u, &done);
    if (m->worlds++ == 0) m->first = done;
    if (!ok) m->failed = done;
    return ok;
}

// Why nothing can be carried over to `next`, or NULL
static const char *carries_nothing(const purr_host_game *next)
{
    const purr_host_game *old = purr_run_game;
    if (!old->layout || !next->layout) return "a build doesn't describe its data layout";
    if (purr_game_players(old->game) != purr_game_players(next->game))
        return "maxPlayers changed, and a match keeps an input for each player it takes";
    return NULL;
}

// What `local` keeps of the match's objects is as the match is now. `alone`: those of the confirmed world too, by the world
// that's shown
static void lent_now(const purr_host_game *game, void *local, const bool alone)
{
    const purr_view_worlds shown = purr_run_session ? purr_session_view(purr_run_session) : (purr_view_worlds){0};
    if (game->local_lent) game->local_lent(local, shown.current, alone ? shown.current : shown.verified);
}

// The local state, carried over to `next`'s data layout into `local`, zeroed
static bool carry_local(const purr_host_game *next, void *local, purr_migration *done)
{
    const purr_host_game *old = purr_run_game;
    purr_run_bind_io(next, local);
    lent_now(old, purr_run_local, true);
    // Its places can have objects of the match's, which the next build may have as values of its own
    const void *const shown = purr_run_session && purr_layout_local_objects(old->layout) ? purr_session_view(purr_run_session).current : NULL;
    uint32_t match_size = 0;
    uint8_t *const match = shown ? packed(old->game->pack_world, shown, &match_size) : NULL;
    const bool ok = carry_world(old->local_pack, purr_run_local, old->layout, &old->layout->local, next->layout, &next->layout->local,
                                next->local_unpack, local, match, match_size, done);
    free(match);
    return ok;
}

// The match and the local state, carried over to `next`'s data layout by
// name. False, having said why and changed nothing, if they can't be.
static bool carry_over(const purr_host_game *next)
{
    const purr_host_game *old = purr_run_game;
    const char *none = carries_nothing(next);
    if (none) {
        reload_say(true, "purr: reloaded, and started over: %s", none);
        return false;
    }
    void *local = calloc(1, next->local_size);
    void *start = calloc(1, next->game->start_size);
    purr_migration local_done = {0};
    match_carry match = {old, next, {0}, {0}, 0};
    bool ok = local && start;
    if (ok) ok = carry_local(next, local, &local_done);
    if (ok) ok = purr_session_migrate(purr_run_session, next->game, carry_match, &match);
    if (!ok) {
        const char *why = local_done.failed[0] ? local_done.failed : match.failed.failed;
        reload_say(true, "purr: reloaded, and started over: %s", why[0] ? why : "there wasn't enough memory");
        if (local) next->local_free(local);
        free(local);
        free(start);
        return false;
    }
    lent_now(next, local, false);
    old->local_free(purr_run_local);
    free(purr_run_local);
    free(purr_run_start);
    purr_run_local = local;
    purr_run_start = start;
    say_carried(old->layout, next->layout, &local_done, &match.first);
    return true;
}

// Runs `next` from now on. With the same data layout, it takes over the match
// and the local state where they are; with another, they're carried over to
// it, and when they can't be, the game starts over.
static void swap(const purr_host_game *next, void *library, const bool unsettled)
{
    const purr_host_game *old = purr_run_game;
    if (reload_before) reload_before(old, next);
    // Release private caches with the code that made their layout, before
    // the new table can reinterpret an equally sized local structure.
    if (old->correct_views) old->correct_views(purr_run_local, &(purr_view_correction){.reset = true});
    // The new build's assets, from the pack the host has, before anything asks
    // it for a default: a field's can name one
    if (next->assets && purr_run_pack) next->assets(purr_run_pack, purr_run_pack_size);
    bool retained = true;
    // A match on the game's own network (purr/network.h) is on transports the
    // old build's C made, whose code goes with it: nothing of that match can
    // be carried into the new build. One on a network the host program
    // supplies is on that program's code, which stays
    const bool own_network = purr_run_network.on
                             && !(reload_network_stays && reload_network_stays(&purr_run_network.network));
    if (own_network) {
        reload_say(true, "purr: the match is on the game's own network, which the new build replaces: starting over");
        retained = false;
        purr_run_end();
        purr_run_game = next;
        purr_run_begin();
    } else if (unsettled) {
        reload_say(true, "purr: reloaded, and started over: the shards never stopped sending each other what the old build wrote");
        retained = false;
        purr_run_end();
        purr_run_game = next;
        purr_run_begin();
    } else if (purr_same_data(purr_run_game, next)) {
        purr_session_set_game(purr_run_session, next->game);
        purr_run_game = next;
        reload_say(false, "purr: reloaded");
    } else if (carry_over(next)) {
        purr_run_game = next;
    } else {
        retained = false;
        purr_run_end();
        purr_run_game = next;
        purr_run_begin();
    }
    if (retained) {
        purr_run_bind_io(next, purr_run_local);
        // Correction caches describe the old build's tagged fields and are
        // presentation state, so they start empty under the new table.
        purr_run_refresh_view_corrector();
        if (next->correct_views) next->correct_views(purr_run_local, &(purr_view_correction){.reset = true});
    }
    if (retained && next->rebind_resources) next->rebind_resources(purr_run_local, true);
    fflush(stdout);
    old->unload();
    library_close(reload.library);
    purr_own_file_remove(reload.loaded_file);
    reload.library = library;
}

// Nothing waits any more: what did runs, or is gone
static void waited(void)
{
    reload.waiting = NULL;
    reload.waiting_file[0] = '\0';
    reload.waiting_room = ROOM_NEW;
    reload.waiting_unwanted = false;
}

// A full reload also resets C and C++ globals: nothing of the old library
// can survive its unloading. The host's filesystem stays open.
static void restart(void)
{
    const purr_host_game *old = purr_run_game;
    if (reload_before) reload_before(old, NULL);
    purr_run_end();
    old->unload();
    library_close(reload.library);
    reload.library = NULL;
    if (reload.waiting) { // A build waiting to take over is the one to start fresh
        library_close(reload.waiting_library);
        purr_own_file_remove(reload.loaded_file);
        ran(reload.waiting_build, reload.waiting_file);
        waited();
    }
    purr_run_game = load(reload.loaded, &reload.library, false, reload.loaded_file, NULL);
    if (!purr_run_game && !purr_run_embedded) exit(1);
    if (!purr_run_game) return; // Another program's game stops, saying why: the program goes on
    if (purr_run_game->assets && purr_run_pack) purr_run_game->assets(purr_run_pack, purr_run_pack_size);
    purr_devices_consume(&purr_run_devices);
    reload.r_down = false;
    reload.dropped_for = 0.0f;
    purr_run_begin();
    reload_say(true, "purr: started over");
    fflush(stdout);
}

// The build waiting to take over does, once the match can change build, or
// after three seconds, starting over
#define RELOAD_WAIT_NS 3000000000ull

static void swap_waiting(const bool unsettled)
{
    swap(reload.waiting, reload.waiting_library, unsettled);
    ran(reload.waiting_build, reload.waiting_file);
    waited();
}

// A build that waited, and a newer one came: it never ran
static void drop_waiting(void)
{
    if (!reload.waiting) return;
    library_close(reload.waiting_library);
    purr_own_file_remove(reload.waiting_file);
    waited();
}

// Whether the build that waits can be let go of: once a room's players were told this machine has it, they may agree on
// it until they hear it's taken back
static bool waiting_free(void)
{
    if (!reload.waiting || reload.waiting_room != ROOM_OFFERED || !purr_run_session
        || purr_session_rebuild_take_back(purr_run_session)) {
        reload.waiting_room = ROOM_NEW;
        return true;
    }
    return false;
}

static void room_notice(const char *format, ...) __attribute__((format(printf, 1, 2)));

static void room_notice(const char *format, ...)
{
    char text[1024];
    va_list values;
    va_start(values, format);
    vsnprintf(text, sizeof text, format, values);
    va_end(values);
    if (reload_notice) reload_notice(text);
    else fprintf(stderr, "%s\n", text);
}

// Whether the room's match can go on with `next`: tried on its worlds before the others are told of it, since the build
// everyone agreed on has to go in. `why`: why not.
static bool room_takes(const purr_host_game *next, char *why, const size_t size)
{
    const purr_host_game *old = purr_run_game;
    const char *refusal = purr_session_consensus_refusal(next->game, purr_run_rate());
    if (!refusal) refusal = purr_session_rebuild_refusal(purr_run_session, next->game);
    if (!refusal && !purr_same_data(purr_run_game, next)) refusal = carries_nothing(next);
    if (refusal) {
        snprintf(why, size, "%s", refusal);
        return false;
    }
    if (purr_same_data(purr_run_game, next)) return true;
    const void *match = purr_session_view(purr_run_session).verified;
    if (next->assets && purr_run_pack) next->assets(purr_run_pack, purr_run_pack_size); // A new field's default can name one
    void *local = calloc(1, next->local_size), *world = calloc(1, next->game->world_size);
    purr_migration done = {0};
    bool ok = local && world && match;
    if (ok) {
        ok = carry_local(next, local, &done);
        purr_run_bind_io(old, purr_run_local);
        next->local_free(local);
    }
    if (ok) {
        match_carry carry = {old, next, {0}, {0}, 0};
        ok = carry_match(&carry, match, world);
        done = carry.failed;
        // One whose simulation is the running one's goes in without a word to the others, who have the world as it is
        if (ok && memcmp(purr_game_simulation(old->game), purr_game_simulation(next->game), 32) == 0
            && old->game->hash_world(match) != next->game->hash_world(world)) {
            ok = false;
            snprintf(done.failed, sizeof done.failed, "it holds the match's data another way, and calls itself the same code");
        }
        if (next->game->free_world) next->game->free_world(world);
    }
    free(local);
    free(world);
    if (!ok) snprintf(why, size, "%s", done.failed[0] ? done.failed : "there wasn't enough memory");
    return ok;
}

// "player 2", "players 2 and 3", "players 2, 3 and 5"
static void players_text(const uint64_t players, char *out, const size_t size)
{
    uint32_t left = 0;
    for (uint32_t p = 0; p < 64u; p++) left += (uint32_t)(players >> p & 1u);
    size_t at = (size_t)snprintf(out, size, left == 1u ? "player" : "players");
    bool first = true;
    for (uint32_t p = 0; p < 64u && at < size; p++) {
        if (!(players >> p & 1u)) continue;
        left--;
        at += (size_t)snprintf(out + at, size - at, "%s%u", first ? " " : left ? ", " : " and ", (unsigned)p + 1u);
        first = false;
    }
}

// How long whom it waits for is nobody's business: another editor on the same project builds the same save meanwhile
#define ROOM_WAIT_NS 10000000000ull

// Says, once, what keeps the room's players from running one player's change
static void say_room_waits(void)
{
    const purr_rebuild_wait wait = purr_session_rebuild_wait_of(purr_run_session);
    const uint64_t now = purr_time_now_ns();
    // One that can't go in here said so
    if (reload.waiting_room == ROOM_REFUSED || (!wait.with && !(wait.without && reload.waiting_room == ROOM_OFFERED))) {
        reload.room_wait_since = 0u;
        reload.room_said = false;
        return;
    }
    if (!reload.room_wait_since) reload.room_wait_since = now;
    if (reload.room_said || now - reload.room_wait_since < ROOM_WAIT_NS) return;
    reload.room_said = true;
    char who[320];
    if (reload.waiting_room == ROOM_OFFERED) {
        players_text(wait.without, who, sizeof who);
        room_notice("purr: your change to the game's code waits: everyone in this Consensus room has to have the same code, and %s "
                    "%s. Give them the change (it goes in for everyone at once then), or leave the room to run it alone.",
                    who, wait.without & ~wait.with ? "didn't get it yet" : "changed the code in another way");
    } else {
        players_text(wait.with, who, sizeof who);
        room_notice("purr: %s changed the game's code in this Consensus room, and this machine doesn't have that change. Get "
                    "it, and it goes in for everyone at once. Until then the match goes on without it.", who);
    }
}

// In a Consensus room no machine is the host, and everyone's runs the same code: a new build goes in on all of them at one
// tick, once each has it (purr_session_rebuild)
static void take_in_room(void)
{
    const purr_session *s = purr_run_session;
    reload.waiting_since = purr_time_now_ns(); // How long it waited here says nothing once the room is left
    // The room still opens, with the build that runs; or its match just ended, and it's left this frame
    if (!s || !purr_session_hostless(s)) {
        reload.waiting_room = ROOM_NEW;
        return;
    }
    if (purr_session_status_of(s).client.state != PURR_SESSION_CONNECTED) return; // Joining, or on its way back
    if (reload.waiting && reload.waiting_room == ROOM_NEW && !reload.waiting_unwanted) {
        char why[512];
        const bool takes = room_takes(reload.waiting, why, sizeof why);
        reload.waiting_room = takes ? ROOM_OFFERED : ROOM_REFUSED;
        reload.room_wait_since = 0u;
        reload.room_said = false;
        if (!takes && !(reload_refused && reload_refused(why))) {
            room_notice("purr: your change to the game's code can't go into the match of this Consensus room: %s. It runs once this "
                        "game leaves the room (Session.Leave(), or start the game again).", why);
        }
    }
    if (reload.waiting && reload.waiting_room == ROOM_OFFERED && purr_session_rebuild(purr_run_session, reload.waiting->game)) {
        take_pack(reload.waiting_pack);
        swap_waiting(false);
        return;
    }
    say_room_waits();
}

static void take_waiting(void)
{
    if (reload.waiting_unwanted && waiting_free()) drop_waiting();
    if (in_room()) {
        take_in_room();
        return;
    }
    reload.waiting_room = ROOM_NEW;
    if (!reload.waiting) return;
    const bool ready = !purr_run_session || purr_session_can_reload(purr_run_session);
    const bool late = purr_time_now_ns() - reload.waiting_since >= RELOAD_WAIT_NS;
    if (ready || late) swap_waiting(!ready);
}

// Swaps in the newest build, if there's a newer one, and starts over if purr
// was asked to.
static void check(void)
{
    char path[4096];
    // Not the next number alone: purr takes the older builds away, so after two between looks the next one is gone
    const uint32_t build = newest_build();
    check_pack(); // Before a new build, which starts with the pack as it is
    if (build > reload.running && waiting_free()) {
        const uint64_t now = purr_time_now_ns();
        if (reload.held != build) {
            drop_held();
            reload.held = build;
            reload.held_since = now;
        }
        void *library = NULL;
        char file[4096];
        bool held = false;
        const purr_host_game *next = load(build, &library, true, file, now - reload.held_since < HELD_NS ? &held : NULL);
        if (!held) { // One that can't be read yet is looked at again; one that doesn't load isn't
            reload.running = build;
            reload.held = 0u;
        }
        if (next) {
            const uint64_t since = reload.waiting ? reload.waiting_since : purr_time_now_ns();
            drop_waiting();
            reload.waiting = next;
            reload.waiting_library = library;
            reload.waiting_build = build;
            reload.waiting_pack = newest_pack(); // A tool's folder counts on from the project's
            snprintf(reload.waiting_file, sizeof reload.waiting_file, "%s", file);
            reload.waiting_since = since;
        }
    }
    take_waiting();

    snprintf(path, sizeof path, "%s/restart", reload.dir);
    if (file_exists(path)) {
        purr_own_file_remove(path);
        reload.restart_requested = true;
    }
}

// A game started with --join or --connect joins again a second after its
// match ends without it leaving: when the server starts over, has another
// build for a moment, or went away and came back.
static void rejoin(const float seconds)
{
    purr_session_request request;
    if (!purr_run_dropped || !purr_run_arguments(&request)
        || (request.kind != PURR_REQUEST_JOIN && request.kind != PURR_REQUEST_CONNECT)) {
        reload.dropped_for = 0.0f;
        return;
    }
    reload.dropped_for += seconds;
    if (reload.dropped_for < 1.0f) return;
    reload.dropped_for = 0.0f;
    purr_run_dropped = false;
    purr_run_request(&request, NULL);
}

#endif
