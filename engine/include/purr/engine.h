#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/jobs.h"
#include "purr/page.h"
#include "purr/session.h"
#include "purr/text.h"

// The copy of the engine a game's code runs on
//
// A game in a library of its own (the one purr/embed.h loads, a build `purr run` takes in as the game is edited) has
// an engine of its own in that library, with its own of everything the engine keeps for the process or for a thread.
// What the host's copy keeps, the game's code never sees: a server that bound its store there would have every
// Storage.Save of the match go nowhere, with nothing said. So what a host sets for the game's code to find, it sets
// through these, the functions of the game's own copy (purr_game.engine), and never by calling one of them itself.
// Where the game is linked into the program there is one copy, and they're the same functions.
//
// Whatever the engine comes to keep for the game's code outside its worlds, its local state and what it's called with
// has to be set through here too.
struct purr_storage;
struct purr_preparation;

typedef struct purr_engine {
    // purr/storage.h: where what a world's code asks of the match's store goes
    void (*storage_bind)(const void *world, struct purr_storage *out);
    void (*storage_unbind)(const void *world);
    // purr/jobs.h: the pool this thread's parallel loops outside a tick take
    const purr_jobs *(*loops_enter)(const purr_jobs *jobs);
    void (*loops_leave)(const purr_jobs *previous);
    // ...and the ticks this thread handed over to run beside its frame, which C a tick and local code share waits for
    void (*tick_beside)(const purr_jobs *jobs, const uint32_t *done, uint32_t *stop);
    void (*tick_ended)(const purr_jobs *jobs, const uint32_t *done);
    void (*ticks_settle)(void);
    // purr/page.h: what a world another machine sent may take
    purr_budget *(*budget_use)(purr_budget *budget);
    // purr/text.h: this thread's heaps for text, before the game's code sets them to its worlds' and after
    void (*text_keep)(purr_heaps *kept[PURR_WORLD_HEAPS]);
    void (*text_put_back)(purr_heaps *const kept[PURR_WORLD_HEAPS]);
    // purr/preparation.h: a scene's preparation, on the thread `worker` (purr_worker_current) has it on
    void (*prepare)(struct purr_preparation *preparation, const void *worker);
} purr_engine;

// This copy's
extern const purr_engine purr_engine_own;

// The copy `game`'s code runs on. A handwritten table that names none is in the program itself.
static inline const purr_engine *purr_engine_of(const purr_game *game)
{
    return game->engine ? game->engine : &purr_engine_own;
}
