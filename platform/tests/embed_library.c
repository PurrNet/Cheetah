// A game in a library of its own has a copy of the engine of its own (purr/engine.h), and what a host sets for the
// game's code has to be set there: where the match's store takes its requests, the calculation a scene's preparation is
// on, what a world somebody sent may take, and the pool a frame's loops have. embed_library.purr is linked into nothing
// here: the first tests hand its table to the engine's own sessions, the last has the embed load it from a folder, one of
// a name this PC's code page may not have.
//
//   purr_platform_embed_library <folder> <the game's library>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/own_file.h"
#ifdef _WIN32
#define LIBRARY_SUFFIX ".dll"
#else
#include <sys/stat.h>
#ifdef __APPLE__
#define LIBRARY_SUFFIX ".dylib"
#else
#define LIBRARY_SUFFIX ".so"
#endif
#endif

#include "purr/embed.h"
#include "purr/embed_load.h"
#include "purr/engine.h"
#include "purr/host.h"
#include "purr/platform.h"
#include "purr/preparation.h"
#include "purr/time.h"

static int failures;

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            failures++; \
        } \
    } while (0)

#define SECOND UINT64_C(1000000000)

static const purr_game *game; // The library's
static void (*hold)(bool);
static int (*steps)(const void *world);

static bool load(const char *path)
{
    char why[512] = "";
    void *library = purr_embed_open_library(path, why, sizeof why);
    if (!library) {
        printf("%s: %s\n", path, why);
        return false;
    }
    const purr_host_game *(*table)(void) = NULL;
    void (*found)(void) = purr_embed_find(library, PURR_HOST_LIBRARY);
    memcpy(&table, &found, sizeof found);
    found = purr_embed_find(library, "library_hold");
    memcpy(&hold, &found, sizeof found);
    found = purr_embed_find(library, "library_steps");
    memcpy(&steps, &found, sizeof found);
    if (!table || !hold || !steps) return false;
    game = table()->game;
    return true;
}

static void *begun(void)
{
    void *world = calloc(1, game->world_size);
    if (!world) abort();
    game->start(world, 1.0f / 30.0f, NULL, 0);
    CHECK(game->prepare_pending(world));
    return world;
}

// Views see what a preparation has done so far, and one whose match has gone ends
static void preparations(void)
{
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: no preparation has a thread of its own\n");
        return;
    }
    for (int cancelled = 0; cancelled < 2; cancelled++) {
        hold(true);
        void *world = begun();
        purr_preparation *state = NULL;
        const uint64_t since = purr_time_now_ns();
        const void *view = NULL;
        while (!view && purr_time_now_ns() - since < 10u * SECOND) {
            CHECK(!purr_preparation_update(&state, game, world, jobs, NULL));
            if (!state) break;
            view = purr_preparation_view(state);
            purr_yield();
        }
        CHECK(view && steps(view) == 1 && steps(world) == 0);
        if (cancelled) {
            const uint64_t before = purr_time_now_ns();
            purr_preparation_free(state);
            CHECK(purr_time_now_ns() - before < 5u * SECOND);
            hold(false);
        } else {
            hold(false);
            while (state && purr_time_now_ns() - since < 20u * SECOND) {
                if (purr_preparation_update(&state, game, world, jobs, NULL)) break;
                purr_yield();
            }
            CHECK(!state && steps(world) == 2);
        }
        game->free_world(world);
        free(world);
    }
}

// A world this machine is sent (4 MB) is refused where that's more than one may take, by the game's own reading of it
static void sent_worlds(void)
{
    for (int fits = 0; fits < 2; fits++) {
        purr_memory_set_world_most((uint64_t)(fits ? 64u : 1u) << 20);
        purr_loopback *net = purr_loopback_create(5);
        purr_server *server = purr_server_create(&(purr_server_desc){.game = game, .tick_rate = 30,
            .transports = {purr_loopback_endpoint(net, 1)}}, 0);
        purr_client *client = purr_client_create(&(purr_client_desc){.game = game,
            .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1), .lead = 2}, 0);
        CHECK(server && client);
        if (!server || !client) return;
        purr_client_status status = {0};
        for (int frame = 1; frame < 600; frame++) {
            const double now = frame / 30.0;
            purr_loopback_set_time(net, now);
            purr_server_update(server, now);
            purr_client_update(client, now);
            status = purr_client_status_of(client);
            if (status.state == PURR_SESSION_CONNECTED || status.state == PURR_SESSION_OFFLINE) break;
        }
        CHECK(status.state == (fits ? PURR_SESSION_CONNECTED : PURR_SESSION_OFFLINE));
        CHECK(fits || (status.reason == PURR_DISCONNECT_FAILED && strstr(status.message, "memory")));
        purr_client_destroy(client);
        purr_server_destroy(server);
        purr_loopback_destroy(net);
    }
    purr_memory_set_world_most(0);
}

static void make_folder(const char *path)
{
#ifdef _WIN32
    wchar_t wide[PURR_OWN_PATH];
    if (purr_own_path(path, wide)) CreateDirectoryW(wide, NULL);
#else
    mkdir(path, 0777);
#endif
}

static bool copy(const char *from, const char *to)
{
    char bytes[65536];
    FILE *in = purr_own_file_open(from, "rb"), *out = in ? purr_own_file_open(to, "wb") : NULL;
    bool ok = out != NULL;
    for (size_t n; ok && (n = fread(bytes, 1, sizeof bytes, in)) > 0;) ok = fwrite(bytes, 1, n, out) == n;
    if (in) fclose(in);
    if (out && fclose(out) != 0) ok = false;
    return ok;
}

// What the match's start, its scene's preparation and a tick save is there for a later tick, and the views' loops have
// the pool
static void embedded(const char *root, const char *library)
{
    char folder[2048], path[2304], data[2304];
    make_folder(root);
    snprintf(folder, sizeof folder, "%s/Été 雪", root); // UTF-8, as the engines hand their projects' folders over
    snprintf(path, sizeof path, "%s/game-1" LIBRARY_SUFFIX, folder);
    snprintf(data, sizeof data, "%s/data", folder);
    make_folder(folder);
    CHECK(copy(library, path));
    char *argv[] = {(char *)"embed", (char *)"--start", (char *)"--data-dir", data};
    purr_embed *embed = purr_embed_create(&(purr_embed_desc){.library_dir = folder, .argc = 4, .argv = argv});
    CHECK(embed != NULL);
    if (!embed) return;
    bool answered = false, pool = false;
    char last[512] = "";
    const uint64_t since = purr_time_now_ns();
    while (!answered && purr_time_now_ns() - since < 20u * SECOND) {
        static purr_embed_input input;
        purr_embed_frame(embed, 1.0f / 60.0f, &input, 800.0f, 600.0f);
        for (purr_embed_said line; purr_embed_log_next(embed, &line);) {
            printf("    [%u] %s\n", (unsigned)line.kind, line.text);
            CHECK(line.kind != PURR_EMBED_LOG_PROBLEM);
            pool |= strcmp(line.text, "the views have the pool") == 0;
            if (strncmp(line.text, "answers: ", 9) == 0) snprintf(last, sizeof last, "%s", line.text);
        }
        answered = strstr(last, "keys") != NULL;
        purr_yield();
    }
    CHECK(strcmp(last, "answers: prepared true 2, started true 1, ticked true 3, none false 0, 3 keys") == 0);
    CHECK(pool || !purr_platform_jobs());
    purr_embed_destroy(embed);
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "purr_platform_embed_library <folder> <the game's library>\n");
        return 2;
    }
    if (!load(argv[2])) return 1;
    CHECK(game->engine && game->engine != &purr_engine_own); // Or there's nothing of this to test
    preparations();
    sent_worlds();
    embedded(argv[1], argv[2]);
    printf(failures ? "FAILED: %d check%s\n" : "ok\n", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
