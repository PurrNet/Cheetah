// A game's table written in C so a full reload can be checked without the
// transpiler: local state, a match, and a C static all have different owners.
#include "purr/host.h"
#include "purr/net.h"

typedef struct world { uint32_t ticks; } world;
static uint32_t starts;
static bool packed; // The host handed this build the run's pack
#ifndef RELOAD_GAME_HASH
#define RELOAD_GAME_HASH 4242 // Another for a build of another layout
#endif
#ifndef RELOAD_TICK_STEP
#define RELOAD_TICK_STEP 1u // Another for a build of the same layout whose code is another
#endif
// The input another program sets (purr_embed_local_value), which a build of another layout has more in, before the rest
typedef struct aim {
#if RELOAD_GAME_HASH != 4242
    float range;
#endif
    float yaw;
    int32_t shots;
} aim;
typedef struct local { uint32_t frames; aim aim; } local;
#ifdef _WIN32
#define NUMBERED_LIBRARY "game-1.dll"
#define NEXT_LIBRARY "game-2.dll"
#elif defined(__APPLE__)
#define NUMBERED_LIBRARY "game-1.dylib"
#define NEXT_LIBRARY "game-2.dylib"
#else
#define NUMBERED_LIBRARY "game-1.so"
#define NEXT_LIBRARY "game-2.so"
#endif

static void start(void *w, float dt, const void *scene, uint32_t seed)
{
    (void)dt;
    (void)scene;
    (void)seed;
    memset(w, 0, sizeof(world));
    printf("reload-test: match started\n");
}

static void tick(void *w, const purr_jobs *jobs)
{
    (void)jobs;
    ((world *)w)->ticks += RELOAD_TICK_STEP;
}

static void copy(void *to, const void *from) { memcpy(to, from, sizeof(world)); }
static uint64_t hash(const void *w) { return purr_hash_finish(((const world *)w)->ticks); }
static void player(void *w, purr_player_id id) { (void)w; (void)id; }

static uint8_t *pack(const void *w, const void *base, const uint8_t *need, uint32_t need_size, bool assets, uint32_t *size)
{
    (void)base;
    (void)need;
    (void)need_size;
    (void)assets;
    uint8_t *bytes = malloc(sizeof(world));
    if (!bytes) abort();
    memcpy(bytes, w, sizeof(world));
    *size = sizeof(world);
    return bytes;
}

static bool unpack(void *w, const void *base, const uint8_t *bytes, uint32_t size)
{
    (void)base;
    if (size != sizeof(world)) return false;
    memcpy(w, bytes, size);
    return true;
}

// A build's defaults can name its assets, so it has the pack before its local
// state is made: a build swapped in while the game runs too.
static bool assets(const uint8_t *bytes, size_t size)
{
    (void)bytes;
    packed = size > 0;
    printf("reload-test: pack of %u bytes\n", (unsigned)size);
    return true;
}

static void local_init(void *l)
{
    memset(l, 0, sizeof(local));
    printf("reload-test: local started static=%u packed=%u\n", (unsigned)++starts, (unsigned)packed);
}

// The next build, as purr publishes one beside the build that runs: whole
// under another name, then renamed into place.
static void publish(const char *from)
{
    FILE *in = fopen(from, "rb");
    FILE *out = in ? fopen("game-2.part", "wb") : NULL;
    char bytes[65536];
    size_t count;
    while (out && (count = fread(bytes, 1, sizeof bytes, in)) > 0) fwrite(bytes, 1, count, out);
    if (in) fclose(in);
    if (out && fclose(out) == 0 && rename("game-2.part", NEXT_LIBRARY) == 0) printf("reload-test: next build published\n");
}

static void local_free(void *l)
{
    printf("reload-test: local freed frames=%u\n", (unsigned)((local *)l)->frames);
}

static void frame(const void *w, const void *previous, float alpha, const void *verified,
                  const void *verified_previous, float verified_alpha, void *l, purr_views *views)
{
    (void)previous;
    (void)alpha;
    (void)verified;
    (void)verified_previous;
    (void)verified_alpha;
    printf("reload-test: frame=%u tick=%u r=%u\n", (unsigned)++((local *)l)->frames,
           w ? (unsigned)((const world *)w)->ticks : 0u, (unsigned)views->devices.keyboard.r.pressed);
    // The watcher retires numbered builds. The host must keep its own loaded
    // copy so a restart remains possible after the original file disappears.
    if (((local *)l)->frames == 5 && getenv("PURR_RELOAD_REMOVE_NUMBERED") && remove(NUMBERED_LIBRARY) == 0)
        printf("reload-test: numbered library removed\n");
    if (((local *)l)->frames == 5 && RELOAD_GAME_HASH == 4242 && getenv("PURR_RELOAD_PUBLISH")) publish(getenv("PURR_RELOAD_PUBLISH"));
    // Two packs made between two looks at the folder, the older ones taken away: what is left is numbered on past a gap
    if (((local *)l)->frames == 5 && getenv("PURR_RELOAD_SKIP_PACK")) {
        FILE *next = remove("pack-1") == 0 ? fopen("pack.part", "wb") : NULL;
        if (next && fputs("the third", next) >= 0 && fclose(next) == 0 && rename("pack.part", "pack-3") == 0)
            printf("reload-test: third pack published\n");
    }
    fflush(stdout);
}

static void frame_time(void *l, float seconds) { (void)l; (void)seconds; }
static bool request(void *l, purr_session_request *r, void *s) { (void)l; (void)r; (void)s; return false; }
static void session(void *l, uint32_t state, purr_player_id id, uint32_t ping, bool server, bool open, const char *room)
{
    (void)l; (void)state; (void)id; (void)ping; (void)server; (void)open; (void)room;
}
static void connected(void *l) { (void)l; }
static void disconnected(void *l, uint32_t reason, const char *message) { (void)l; (void)reason; (void)message; }
static int32_t current_tick(const void *w) { return (int32_t)((const world *)w)->ticks; }
static void unload(void)
{
    printf("reload-test: unloaded static=%u\n", (unsigned)starts);
}

static const purr_game game = {
    .hash = RELOAD_GAME_HASH,
    .world_size = sizeof(world),
    .start_size = 1,
    .start = start,
    .tick = tick,
    .copy_world = copy,
    .hash_world = hash,
    .pack_delta = pack,
    .unpack_delta = unpack,
    .player_joined = player,
    .player_left = player,
};

PURR_HOST_EXPORT uint64_t purr_host_library_shape(void)
{
#ifdef RELOAD_OTHER_SHAPE
    return PURR_HOST_SHAPE + 1; // As a library another purr built says: the host doesn't load it
#else
    return PURR_HOST_SHAPE;
#endif
}

// Which purr built it, as purr writes for a game's library: a host that says which built it loads only its own
#ifndef RELOAD_MADE_BY
#define RELOAD_MADE_BY "9.9.9-test (0000000000000001)"
#endif
PURR_HOST_EXPORT const char *purr_host_library_made_by(void)
{
    return RELOAD_MADE_BY;
}

// What the build says its types are, for an embed: which build it is
static uint32_t schema(char *text, const uint32_t capacity)
{
    char said[64];
    const int size = snprintf(said, sizeof said, "hash %u step %u", (unsigned)RELOAD_GAME_HASH, (unsigned)RELOAD_TICK_STEP);
    if (text && capacity) snprintf(text, capacity, "%s", said);
    return (uint32_t)size;
}

// The input's layout, which the inspector's table has as a dev build's does: the game itself says none, so a build of
// another starts it over
static void aim_defaults(void *value)
{
    memset(value, 0, sizeof(aim));
#if RELOAD_GAME_HASH != 4242
    ((aim *)value)->range = 7.0f;
#endif
}

static const purr_inspect_api *inspect(void)
{
    static const purr_layout_field fields[] = {
#if RELOAD_GAME_HASH != 4242
        {.name = "range", .type = "float", .kind = PURR_LAYOUT_FLOAT, .dim = 1, .decl = -1, .offset = offsetof(aim, range), .size = 4},
#endif
        {.name = "yaw", .type = "float", .kind = PURR_LAYOUT_FLOAT, .dim = 1, .decl = -1, .offset = offsetof(aim, yaw), .size = 4},
        {.name = "shots", .type = "int", .kind = PURR_LAYOUT_INT, .dim = 1, .decl = -1, .offset = offsetof(aim, shots), .size = 4},
    };
    static const purr_layout_type types[] = {
        {.name = "Aim", .size = sizeof(aim), .field_count = sizeof fields / sizeof fields[0], .fields = fields, .defaults = aim_defaults},
    };
    static const purr_layout layout = {.type_count = 1, .types = types, .match = {.input = 0}, .local = {.input = -1}};
    static const purr_inspect_api api = {.layout = &layout};
    return &api;
}

static bool write_local(void *l, const int32_t type, const uint64_t birth, const uint64_t lineage, const void *value, const uint32_t size)
{
    (void)birth;
    (void)lineage;
    if (type != 0 || size < sizeof(aim)) return false;
    memcpy(&((local *)l)->aim, value, sizeof(aim));
    return true;
}

static bool read_local_field(const void *l, const int32_t type, const uint32_t offset, const uint64_t birth, const uint64_t lineage,
                             purr_packet *out)
{
    (void)birth;
    (void)lineage;
    if (type != 0 || offset > sizeof(aim) - 4u) return false;
    if (!out->bytes) out->bytes = malloc(out->capacity = 4u);
    if (!out->bytes) abort();
    memcpy(out->bytes, (const uint8_t *)&((const local *)l)->aim + offset, 4);
    out->size = 4u;
    return true;
}

static const int32_t inputs[] = {0}; // The Aim, which the program sets
static const purr_embed_game embed = {
    .schema = schema, .player_camera = -1, .write_local = write_local, .read_local_field = read_local_field,
    .input_count = 1, .inputs = inputs,
};

PURR_HOST_EXPORT const purr_host_game *purr_host_library(void)
{
    static const purr_host_game host = {
        .game = &game,
        .local_size = sizeof(local),
        .local_init = local_init,
        .local_free = local_free,
        .frame = frame,
        .frame_time = frame_time,
        .take_request = request,
        .set_session = session,
        .connected = connected,
        .disconnected = disconnected,
        .tick = current_tick,
        .assets = assets,
        .unload = unload,
        .embed = &embed,
        .inspect = inspect,
    };
    return &host;
}
