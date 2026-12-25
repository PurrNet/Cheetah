// A trusted worker for the Unity race. The supervisor selects this executable
// and the room parameters. The only stdin bytes are the relay's closed ticks.
#ifdef PURR_VERIFY_LIBRARY
#include "purr/host.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#else
#include "game.h"
#endif
#include "purr/session.h"
#include "purr/time.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint32_t number(const char *text, uint32_t limit)
{
    uint64_t n = 0;
    for (; *text; text++) {
        if (*text < '0' || *text > '9') return 0;
        n = n * 10 + (unsigned)(*text - '0');
        if (n > limit) return 0;
    }
    return (uint32_t)n;
}

static bool read_hex(const char *text, uint8_t bytes[32])
{
    static const char digits[] = "0123456789abcdef";
    if (strlen(text) != 64) return false;
    for (unsigned i = 0; i < 32; i++) {
        const char *hi = strchr(digits, text[2 * i]), *lo = strchr(digits, text[2 * i + 1]);
        if (!hi || !lo) return false;
        bytes[i] = (uint8_t)((hi - digits) * 16 + (lo - digits));
    }
    return true;
}

#ifdef PURR_VERIFY_LIBRARY
// Only the supervisor's private copy of a known local player build is eligible.
// Loading runs native code. These checks are compatibility checks, not isolation.
static HMODULE open_player(int argc)
{
    int count = 0;
    wchar_t **args = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!args) return NULL;
    HMODULE library = NULL;
    if (count == argc) {
        const wchar_t *path = args[2];
        if (((path[0] >= L'A' && path[0] <= L'Z') || (path[0] >= L'a' && path[0] <= L'z')) &&
            path[1] == L':' && (path[2] == L'\\' || path[2] == L'/'))
            library = LoadLibraryExW(path, NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    }
    LocalFree(args);
    return library;
}

// Match the table checks in platform/src/reload_library.inc. This worker
// supports only self-contained games, with no external asset pack.
static const purr_host_game *player_game(HMODULE library, const char *producer, const uint8_t id[32], uint32_t capacity)
{
    if (!library) return NULL;
    uint64_t (*shape)(void) = NULL;
    const char *(*made_by)(void) = NULL;
    const purr_host_game *(*load)(void) = NULL;
    FARPROC symbol = GetProcAddress(library, PURR_HOST_LIBRARY_SHAPE);
    memcpy(&shape, &symbol, sizeof shape);
    symbol = GetProcAddress(library, PURR_HOST_LIBRARY_MADE_BY);
    memcpy(&made_by, &symbol, sizeof made_by);
    symbol = GetProcAddress(library, PURR_HOST_LIBRARY);
    memcpy(&load, &symbol, sizeof load);
    if (!shape || shape() != PURR_HOST_SHAPE || !made_by || !load) return NULL;
    const char *tool = made_by();
    if (!tool || strcmp(tool, producer)) return NULL;
    const purr_host_game *host = load();
    if (!host || host->assets || !host->game || !host->game->world_size ||
        purr_game_players(host->game) != capacity || memcmp(purr_game_simulation(host->game), id, 32)) return NULL;
    return host;
}
#endif

// Only the linked reference knows the race's fields. The generic worker
// supplies the same per-tick hashes without reading a generated game layout.
static bool outcome(const void *state, const uint64_t *hashes, uint32_t applied, bool finished, double ms)
{
#ifdef PURR_VERIFY_LIBRARY
    (void)state;
    if (printf("{\"applied\":%u,\"finished\":%s,\"ms\":%.3f}\n", applied, finished ? "true" : "false", ms) < 0)
        return false;
#else
    const purr_world *world = state;
    if (world->arch0_Round.count != 1) return false;
    const Round r = purr_row_Round(&world->arch0_Round, &purr_columns_arch0_Round, purr_column_arch0_Round_Round, 0);
    if (printf("{\"applied\":%u,\"finished\":%s,\"ms\":%.3f,\"ticks\":%d,\"ready\":%d,\"players\":%d,"
               "\"jumps\":%d,\"lastDriver\":%u,\"racers\":%d,\"speeds\":%d,\"distance\":%d}\n",
               applied, finished ? "true" : "false", ms, r.ticks, r.ready, r.players, r.jumps,
               r.lastDriver.id, r.racers, r.speeds, r.distance) < 0) return false;
#endif
    uint8_t block[4096];
    for (uint32_t i = 0; i < applied;) {
        size_t used = 0;
        while (used < sizeof block && i < applied) {
            uint64_t hash = hashes[i++];
            for (int j = 0; j < 8; j++, hash >>= 8) block[used++] = (uint8_t)hash;
        }
        if (fwrite(block, 1, used, stdout) != used) return false;
    }
    return fflush(stdout) == 0;
}

int main(int argc, char **argv)
{
#ifdef PURR_VERIFY_LIBRARY
    if (argc != 15 || strcmp(argv[1], "--library") || !*argv[3]) return 2;
    const char *producer = argv[3];
    uint8_t id[32];
    const uint32_t capacity = number(argv[5], PURR_PLAYERS_MOST);
    if (capacity < 2 || !read_hex(argv[4], id) || !memcmp(id, (const uint8_t[32]){0}, 32)) return 2;
    argc -= 5;
    argv += 5;
#else
    if (argc == 2 && !strcmp(argv[1], "--identity")) {
        for (int i = 0; i < 32; i++) printf("%02x", (unsigned)purr_game_api.simulation[i]);
        return 0;
    }
#endif
    if (argc != 10 || strcmp(argv[1], "--frames")) return 2;
    const bool finish = !strcmp(argv[3], "--finish");
    if (!finish && strcmp(argv[3], "--sealed")) return 2;
    uint8_t simulation[32], digest[32];
    const uint32_t ticks = number(argv[2], 216000), protocol = number(argv[4], 4);
    const uint32_t players = number(argv[5], 64), seed = number(argv[6], INT32_MAX), size = number(argv[7], ticks * 17053u);
    if (!ticks || protocol < 2 || protocol > 4 || (finish && protocol != 3 && protocol != 4) || players < 2 || !seed || !size ||
        !read_hex(argv[8], simulation) || !read_hex(argv[9], digest)) return 2;
#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY) < 0 || _setmode(_fileno(stdout), _O_BINARY) < 0) return 2;
#endif
#ifdef PURR_VERIFY_LIBRARY
    if (memcmp(simulation, id, 32) || players > capacity) return 1;
    HMODULE library = open_player(argc + 5);
    const purr_host_game *host = player_game(library, producer, id, capacity);
    if (!host) {
        if (library) FreeLibrary(library);
        fputs("Check the staged player library, ABI, producer, simulation ID and capacity. Asset packs are unsupported.\n", stderr);
        return 1;
    }
    const purr_game *game = host->game;
#else
    const purr_game *game = &purr_game_api;
#endif
    uint8_t *data = malloc(size);
    uint64_t *hashes = calloc(ticks, sizeof *hashes);
    void *world = calloc(1, game->world_size);
    const purr_consensus_record record = {.simulation = simulation, .digest = digest, .data = data, .size = size,
        .players = players, .seed = seed, .ticks = ticks, .legacy = protocol == 2, .compact = protocol == 4};
    uint32_t applied = 0;
    bool ok = false;
    if (world && data && hashes && fread(data, 1, size, stdin) == size && fgetc(stdin) == EOF && !ferror(stdin)) {
        const uint64_t start = purr_time_now_ns();
        if (purr_consensus_verify(game, &record, world, hashes, &applied)) {
            // A prefix can be well-formed and correctly signed but still
            // end before or after the game's actual finish. Publish nothing
            // until the simulation proves this exact last decision.
            const bool finished = game->ended && game->ended(world);
            if (!finish || (applied == ticks && finished))
                ok = outcome(world, hashes, applied, finished, (double)(purr_time_now_ns() - start) / 1e6);
            if (game->free_world) game->free_world(world);
        }
    }
    free(world);
    free(hashes);
    free(data);
#ifdef PURR_VERIFY_LIBRARY
    if (host->unload) host->unload();
    FreeLibrary(library);
#endif
    if (!ok) fputs("Unable to verify the sealed race. Check the game, room parameters and archive.\n", stderr);
    return ok ? 0 : 1;
}
