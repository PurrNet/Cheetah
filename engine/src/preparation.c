#include "purr/preparation.h"

#include <stdlib.h>
#include <stdio.h>

#include "purr/engine.h"
#include "purr/page.h"
#include "purr/worker.h"
#include "purr/time.h"
#include "purr/storage.h"

struct purr_preparation {
    const purr_game *game;
    const purr_jobs *jobs;
    purr_workers *workers;
    uint32_t ticket;
    void *world;
    void *published, *view;
    uint8_t *input;
    uint32_t input_size, locked;
    const void *source;
    uint64_t source_hash;
    purr_event_log events;
    purr_event_log *per_player;
    uint32_t players;
    // The server's: what preparation asks of the match's store (Storage.Save, Load), handed to the server's own
    // requests as the prepared world becomes the match's. A player's machine's preparation asks nothing
    bool asks;
    purr_storage store;
};

static PURR_THREAD_LOCAL purr_preparation *current;

static uint8_t *pack(const purr_game *game, const void *world, uint32_t *size)
{
    *size = game->pack_world(world, NULL, 0);
    uint8_t *bytes = purr_alloc(*size);
    if (!*size || game->pack_world(world, bytes, *size) != *size) {
        fputs("purr: couldn't capture the scene preparation world\n", stderr);
        abort();
    }
    return bytes;
}

static void unpack(const purr_game *game, void *world, const uint8_t *bytes, uint32_t size)
{
    if (!game->unpack_world(world, bytes, size)) {
        fputs("purr: couldn't restore the scene preparation world\n", stderr);
        abort();
    }
}

static void free_world(const purr_game *game, void *world)
{
    if (!world) return;
    if (game->free_world) game->free_world(world);
    free(world);
}

void purr_preparation_publish(void *world)
{
    purr_preparation *p = current;
    if (!p || p->world != world || purr_worker_cancelled()) return;
    // Page reference counts are not atomic. Neither a live worker nor its
    // published view may share COW pages with a world another thread uses.
    uint32_t size;
    uint8_t *bytes = pack(p->game, world, &size);
    void *snapshot = purr_alloc_zeroed(1, p->game->world_size);
    unpack(p->game, snapshot, bytes, size);
    free(bytes);
    while (__atomic_exchange_n(&p->locked, 1u, __ATOMIC_ACQUIRE)) {
        if (purr_worker_cancelled()) { free_world(p->game, snapshot); return; }
        purr_yield();
    }
    purr_memory_sync();
    free_world(p->game, p->published);
    p->published = snapshot;
    __atomic_store_n(&p->locked, 0u, __ATOMIC_RELEASE);
}

const void *purr_preparation_view(const purr_preparation *p) { return p ? p->view : NULL; }

// In the engine copy the game's code runs on (purr_preparation_run): what the thread is given here, `current` too, is
// what that code finds
static void run(void *context)
{
    purr_preparation *p = context;
    // The thread's heaps for text, which the world's code sets to its own, are as they were after: with no pool to
    // run on, this is the caller's thread, whose world they are, and the prepared world is freed once it's copied
    purr_heaps *heaps[PURR_WORLD_HEAPS];
    purr_text_keep(heaps);
    const purr_jobs *previous = purr_worker_enter(p->jobs);
    purr_preparation *outer = current;
    current = p;
    unpack(p->game, p->world, p->input, p->input_size);
    if (p->asks) purr_storage_bind(p->world, &p->store);
    p->game->prepare(p->world, p->jobs, p->per_player, &p->events);
    if (p->asks) purr_storage_unbind(p->world);
    current = outer;
    purr_worker_leave(previous);
    purr_text_put_back(heaps);
}

void purr_preparation_run(purr_preparation *p, const void *worker)
{
    purr_worker_continue(worker, run, p);
}

static void prepare(void *context)
{
    purr_preparation *p = context;
    purr_engine_of(p->game)->prepare(p, purr_worker_current());
}

bool purr_preparation_update(purr_preparation **state, const purr_game *game,
                             void *world, const purr_jobs *jobs, purr_event_log *events)
{
    return purr_preparation_update_clients(state, game, world, jobs, NULL, events);
}

bool purr_preparation_update_clients(purr_preparation **state, const purr_game *game,
                                     void *world, const purr_jobs *jobs, purr_event_log *per_player, purr_event_log *events)
{
    return purr_preparation_update_server(state, game, world, jobs, per_player, events, NULL);
}

bool purr_preparation_update_server(purr_preparation **state, const purr_game *game, void *world, const purr_jobs *jobs,
                                    purr_event_log *per_player, purr_event_log *events, purr_storage *store)
{
    if (!game->prepare_pending || !game->prepare) return true;
    purr_preparation *p = *state;
    if (p && (p->game != game || p->source != world || p->source_hash != game->hash_world(world))) {
        purr_preparation_free(p);
        *state = NULL;
        p = NULL;
    }
    if (!p) {
        if (!game->prepare_pending(world)) return true;
        p = *state = purr_alloc_zeroed(1, sizeof *p);
        p->game = game;
        p->jobs = jobs;
        p->world = purr_alloc_zeroed(1, game->world_size);
        p->source = world;
        p->source_hash = game->hash_world(world);
        p->input = pack(game, world, &p->input_size);
        if (per_player) {
            p->players = purr_game_players(game);
            p->per_player = purr_alloc_zeroed(p->players, sizeof *p->per_player);
        }
        p->asks = store != NULL && game->stored != NULL;
        p->ticket = purr_worker_start(&p->workers, jobs, prepare, NULL, p);
    }
    if (!purr_worker_poll(p->workers, p->ticket)) {
        if (!__atomic_exchange_n(&p->locked, 1u, __ATOMIC_ACQUIRE)) {
            purr_memory_sync();
            if (p->published) {
                free_world(game, p->view);
                p->view = p->published;
                p->published = NULL;
            }
            __atomic_store_n(&p->locked, 0u, __ATOMIC_RELEASE);
        }
        return false;
    }
    game->copy_world(world, p->world);
    if (store) purr_storage_take(store, &p->store);
    if (events) purr_event_log_take(events, &p->events);
    if (per_player && p->per_player)
        for (uint32_t i = 0; i < p->players; i++) purr_event_log_take(&per_player[i], &p->per_player[i]);
    purr_preparation_free(p);
    *state = NULL;
    return !game->prepare_pending(world);
}

void purr_preparation_free(purr_preparation *p)
{
    if (!p) return;
    purr_workers_free(p->workers);
    free_world(p->game, p->world);
    free_world(p->game, p->published);
    free_world(p->game, p->view);
    free(p->input);
    purr_event_log_free(&p->events);
    for (uint32_t i = 0; i < p->players; i++) purr_event_log_free(&p->per_player[i]);
    free(p->per_player);
    purr_storage_free(&p->store);
    free(p);
}
