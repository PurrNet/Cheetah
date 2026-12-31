// Hot reloading, for `purr run` (see purr/host.h). purr rebuilds the game as a
// library whenever a .purr file changes: game-1, game-2 and so on, each renamed
// into place once it's whole. Between two frames, the host loads the newest
// and runs it from then on. A file of its own, since it includes the operating
// system's headers.
//
// On the web, each build is a program of its own instead. The page asks the
// running one for its state (purr_reload_save), then starts the new one in its
// place (platform/web/purr.js), which carries that state over.

#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__wasm__)
#define _DEFAULT_SOURCE // dlopen under strict C
#endif

#include "purr/host.h"
#include "purr/migrate.h"
#include "purr/shard_coordinator.h"

#include "reload_library.inc"

#if defined(__wasm__)

#include "purr_web.h"

_Noreturn void purr_host_run_library(const purr_run_desc *desc, const char *dir)
{
    (void)desc;
    (void)dir;
    fprintf(stderr, "purr: web builds reload with purr_host_run_web\n");
    exit(1);
}

// What a program leaves the next one: this, then its layout (packed), its
// match's world as the server has it and its local state, as bytes
// (purr_world_pack, purr_local_pack), its frame's views (purr_run_views: the
// devices as its last frame had them, so a button held across the reload
// isn't pressed again), and a sharded match's every shard as a checkpoint
// (purr_session_save_shards), each 8-aligned.
#define SAVED_MAGIC 0x53525552u // Versioned host state

typedef struct saved {
    uint32_t size; // Of it all, first, for the page
    uint32_t magic;
    uint64_t hash;    // Its game's: the same one has the same layout
    purr_player_set players; // In the match
    uint32_t layout, layout_size;
    uint32_t world, world_size; // 0 bytes outside a match
    uint32_t local, local_size;
    uint32_t views, views_size;
    uint32_t shards, shards_size; // 0 bytes but for a sharded match on this machine
    uint64_t cookie;              // ...whose player comes back with this
} saved;

static uint32_t align8(const uint32_t n)
{
    return (n + 7u) & ~7u;
}

// For the page, before it asks for the state: whether this program can hand
// its match over now. A sharded match changes build at a moment nothing the
// old build wrote is on its way between its shards (purr_session_can_reload),
// which the page waits a while for.
__attribute__((export_name("purr_reload_ready"))) uint32_t purr_reload_ready(void)
{
    return !purr_run_session || purr_session_can_reload(purr_run_session);
}

// For the page, before it starts the next build: where this program's state
// is, starting with its size, or 0 when there's none to carry over. It stays
// until the program goes.
__attribute__((export_name("purr_reload_save"))) uint32_t purr_reload_save(void)
{
    const purr_host_game *game = purr_run_game;
    if (!game || !game->layout || !purr_run_local) return 0;
    uint32_t shards_size = 0;
    uint64_t cookie = 0;
    uint8_t *shards = purr_run_session ? purr_session_save_shards(purr_run_session, &shards_size, &cookie) : NULL;
    if (!shards && game->game->shards && purr_run_session && purr_session_status_of(purr_run_session).server) {
        printf("purr: reloaded, and started over: the shards didn't finish sending the old build's data\n");
        return 0;
    }
    if (game->rebind_resources) game->rebind_resources(purr_run_local, true);
    uint32_t layout_size = 0;
    void *layout = purr_layout_pack(game->layout, &layout_size);
    if (!layout) return 0;
    const void *world = purr_session_server_world(purr_run_session);
    const purr_session_status status = purr_session_status_of(purr_run_session);
    const int32_t player = purr_player_index(status.client.player);
    saved h = {0};
    h.magic = SAVED_MAGIC;
    h.hash = game->game->hash;
    if (world && player >= 0) purr_players_add(&h.players, (uint32_t)player);
    h.layout = align8(sizeof h);
    h.layout_size = layout_size;
    h.world = align8(h.layout + layout_size);
    h.world_size = world ? game->game->pack_world(world, NULL, 0) : 0u;
    h.local = align8(h.world + h.world_size);
    if (game->local_lent) game->local_lent(purr_run_local, world, world);
    h.local_size = game->local_pack(purr_run_local, NULL, 0);
    h.views = align8(h.local + h.local_size);
    h.views_size = sizeof purr_run_views;
    h.shards = align8(h.views + h.views_size);
    h.shards_size = shards_size;
    h.cookie = cookie;
    h.size = h.shards + h.shards_size;
    uint8_t *block = malloc(h.size);
    if (!block) {
        free(layout);
        free(shards);
        return 0;
    }
    memset(block, 0, h.size);
    memcpy(block, &h, sizeof h);
    memcpy(block + h.layout, layout, layout_size);
    if (world) game->game->pack_world(world, block + h.world, h.world_size);
    game->local_pack(purr_run_local, block + h.local, h.local_size);
    memcpy(block + h.views, &purr_run_views, h.views_size);
    if (shards) memcpy(block + h.shards, shards, h.shards_size);
    free(layout);
    free(shards);
    return (uint32_t)(uintptr_t)block;
}

// Each shard's world in a sharded match's checkpoint, carried over to this
// build's layout
typedef struct shard_carry {
    const purr_layout *old;
    purr_migration first;
    purr_migration failed;
    int worlds;
} shard_carry;

static uint8_t *carry_shard(void *user, const uint32_t shard, const uint8_t *world, const uint32_t size, uint32_t *out_size)
{
    (void)shard;
    shard_carry *m = user;
    const purr_layout *now = purr_run_game->layout;
    void *carried = NULL;
    purr_migration done = {0};
    const bool ok = purr_migrate_world(m->old, &m->old->match, world, size, now, &now->match, &carried, out_size, &done);
    if (m->worlds++ == 0) m->first = done;
    if (!ok) {
        m->failed = done;
        free(carried);
        return NULL;
    }
    return carried;
}

// Goes on from what the last program left, if anything: false to start the
// game as it would anyway, having said why when something was left.
static bool resume(void)
{
    const purr_host_game *game = purr_run_game;
    const uint32_t size = purr_web_resume_size();
    if (size < sizeof(saved) || !game->layout) return false;
    uint8_t *block = malloc(size);
    if (!block) return false;
    purr_web_resume_copy(block);
    saved h;
    memcpy(&h, block, sizeof h);
    const bool whole = h.magic == SAVED_MAGIC && h.size == size && h.layout <= size && h.layout_size <= size - h.layout
                    && h.world <= size && h.world_size <= size - h.world && h.local <= size
                    && h.local_size <= size - h.local && h.views <= size && h.views_size <= size - h.views
                    && h.shards <= size && h.shards_size <= size - h.shards;
    const purr_layout *old = whole ? purr_layout_unpack(block + h.layout, h.layout_size) : NULL;
    if (!old) {
        printf("purr: reloaded, and started over: the last build's state was lost\n");
        free(block);
        return false;
    }

    void *local = calloc(1, game->local_size);
    void *world = h.world_size ? calloc(1, game->game->world_size) : NULL;
    purr_migration local_done = {0};
    purr_migration match_done = {0};
    bool ok = local && (world || !h.world_size);
    if (ok) {
        purr_run_bind_io(game, local);
        ok = carry_bytes(old, &old->local, block + h.local, h.local_size, game->layout, &game->layout->local,
                         game->local_unpack, local, h.world_size ? block + h.world : NULL, h.world_size, &local_done);
    }
    if (ok && world) {
        ok = carry_bytes(old, &old->match, block + h.world, h.world_size, game->layout, &game->layout->match,
                         game->game->unpack_world, world, NULL, 0u, &match_done);
    }
    // A sharded match: every shard's world, carried over in its checkpoint
    uint8_t *shards = NULL;
    uint32_t shards_size = 0;
    // (the checkpoint becomes this build's either way: one is only loaded by the build it says made it)
    if (ok && h.shards_size && h.hash == game->game->hash) {
        shards = purr_shard_checkpoint_rewrite(block + h.shards, h.shards_size, NULL, NULL, purr_game_simulation(game->game),
                                               game->game->hash, &shards_size);
        ok = shards != NULL;
    } else if (ok && h.shards_size) {
        shard_carry carry = {old, {0}, {0}, 0};
        shards = purr_shard_checkpoint_rewrite(block + h.shards, h.shards_size, carry_shard, &carry, purr_game_simulation(game->game),
                                               game->game->hash, &shards_size);
        ok = shards != NULL;
        match_done = ok ? carry.first : carry.failed;
    }
    if (!ok) {
        const char *why = local_done.failed[0] ? local_done.failed : match_done.failed;
        printf("purr: reloaded, and started over: %s\n", why[0] ? why : "there wasn't enough memory");
        if (local) game->local_free(local);
        if (world) game->game->free_world(world);
        free(local);
        free(world);
        free(shards);
        free(block);
        return false;
    }

    if (game->local_lent) game->local_lent(local, world, world); // (No world: a sharded match's, or none)
    if (game->rebind_resources) game->rebind_resources(local, false);
    purr_run_local = local;
    purr_run_start = calloc(1, game->game->start_size);
    purr_run_kept_start = calloc(1, game->game->start_size);
    if (!purr_run_start || !purr_run_kept_start) abort();
    purr_run_session = purr_run_new_session();
    if (world) purr_session_start_from(purr_run_session, world, h.players, purr_run_now);
    if (shards) purr_session_start_shards_from(purr_run_session, shards, shards_size, h.cookie, purr_run_now);
    free(shards);
    if (h.views_size == sizeof purr_run_views) {
        memcpy(&purr_run_views, block + h.views, sizeof purr_run_views);
        // What the host lends a frame was the old program's memory: this one's frames set their own
        purr_run_views.jobs = NULL;
        purr_run_views.worker_limits = NULL;
        purr_run_views.profile = NULL;
    }
    if (h.hash == game->game->hash) printf("purr: reloaded\n");
    else say_carried(old, game->layout, &local_done, &match_done);
    if (world) game->game->free_world(world);
    free(world);
    free(block);
    return true;
}

// The page fetched another pack from purr (a named file changed): the game loads it.
__attribute__((export_name("purr_pack_changed"))) void purr_pack_changed(void)
{
    purr_run_load_assets();
}

_Noreturn void purr_host_run_web(const purr_run_desc *desc, const purr_host_game *game)
{
    purr_run_game = game;
    purr_run_open(desc);
    purr_run_load_assets();
    if (!resume()) purr_run_begin();
    purr_platform_run(purr_run_frame, NULL);
}

#else

static void restart_input(purr_devices *devices)
{
    purr_keyboard *k = &devices->keyboard;
    const bool ctrl = k->leftCtrl.held || k->rightCtrl.held;
    if (ctrl && !reload.r_held && (k->r.held || (k->r.down && !reload.r_down))) reload.restart_requested = true;
    reload.r_held = k->r.held;
    if (ctrl) k->r = (purr_button){0};
}

static int reload_frame(void *user, const float seconds)
{
    reload.since_check += seconds;
    if (reload.since_check >= 0.1f) {
        reload.since_check = 0.0f;
        check();
    }
    take_waiting(); // Every frame: a sharded match can change build only now and then
    const int code = purr_run_frame(user, seconds);
    reload.r_down = purr_run_devices.keyboard.r.down;
    if (reload.restart_requested) {
        check(); // A new build, if one is ready, is the one to start fresh.
        restart();
        reload.restart_requested = false;
    }
    rejoin(seconds);
    purr_platform_next_frame(0.1 - reload.since_check); // New builds, whatever the tick rate
    return code;
}

static uint32_t first_build(void)
{
    return 1u;
}

_Noreturn void purr_host_run_library(const purr_run_desc *desc, const char *dir)
{
    reload.dir = dir;
    library_made_by = desc ? desc->made_by : NULL;
    const purr_host_game *game = load_first(first_build);
    if (!game) exit(1);
    purr_run_game = game;
    purr_run_input = restart_input;
    reload_before = purr_run_travel_reload; // A paused match's recording, kept or let go with the build that made it
    purr_run_open(desc);
    check_pack(); // The pack purr wrote with the first build, where the game has assets
    purr_run_begin();
    purr_platform_run(reload_frame, NULL);
}

#endif
