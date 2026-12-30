#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "purr/entity.h"
#include "purr/net.h"
#include "purr/player.h"
#include "purr/tasks.h"

// The waits of a match that hides state, for the player they're told to.
// A player's machine runs the match it
// sees, coroutines included, and a wait it never saw start is one it can't go
// on with: so a repair, and the whole of what a player may have, end in a
// section with the waits of what the player sees. Which waits a player may be
// told, and what is told of one, is generated for each game
// (compiler/src/client_waits_codegen.inc). Here is what's alike for all of
// them: which waits two worlds differ in, the section's bytes, and taking them.
//
// A wait goes by where it started: the identity clock then, and its cause (as a
// spawned entity's lineage). Every machine that ran the start has it by the
// same two numbers, so one a player started itself and one it was told are the
// same wait. Its order among the others is each world's own number, so the
// section says its place among the waits that started at the same clock.

typedef struct purr_client_wait_kind {
    uint32_t born, path; // Where a row keeps the clock it started at, and its cause
    uint32_t size;       // A row's bytes
    uint32_t handle;     // Where a row keeps its handle's number, 0 where nothing kept it; or 0: no task of the kind is kept
    bool told;           // Whether any wait of this kind is ever told
    bool entities;       // What it's told with names entities: whether it may be told goes by who sees those too
} purr_client_wait_kind;

typedef struct purr_client_wait_game {
    const purr_task_tables *tables;
    const purr_client_wait_kind *kinds; // One for each of `tables`' kinds
    size_t clock, order;                // Where a world keeps its identity clock, and the order the next task takes
    void (*use)(const void *world);     // Has the thread read the world's text and lists
    // Whether a recipient may be told a wait, as its row is now
    bool (*told)(const void *world, uint32_t kind, uint32_t row, purr_player_id recipient);
    // What is told of it: where it stopped, and what it goes on with. Times count from `now`
    void (*put)(const void *world, uint32_t kind, uint32_t row, purr_writer *out, int32_t now);
    // ...read into its row, whose own frame goes first. `wake`: it says when the task looks again, where that isn't at
    // every tick. False: the bytes aren't one
    bool (*get)(void *world, uint32_t kind, uint32_t row, purr_reader *in, int32_t now, int32_t *wake);
    void (*keep)(void *world, uint32_t kind, uint32_t row); // Its handle is kept (purr_task_handle_of)
    void (*end)(void *world, uint32_t kind, uint32_t row);
    purr_entity (*scene)(const void *world, purr_entity e); // The scene an entity is in
    uint64_t (*name)(purr_entity e);                        // An entity's name in what a player is sent
    // The entities a recipient has by the first `bytes` of their names. False where one has none, or two
    bool (*find)(const void *world, const uint64_t *names, uint32_t count, uint32_t bytes, purr_entity *found);
} purr_client_wait_game;

// A wait two worlds differ in
typedef struct purr_client_wait {
    uint32_t kind, row; // Its row in the world, unless it's over
    purr_entity owner, scene;
    uint64_t born, path;
    uint64_t sum;   // What is told of it, as a number; 0 where it's over
    bool over;      // The recipient has it, and it ended
    bool untold;    // The world before has it too, where it isn't told
} purr_client_wait;

typedef struct purr_client_waits {
    purr_client_wait *items;
    uint32_t count, room;
} purr_client_waits;

// The waits `recipient` may be told in `world` that differ from those of `before` (NULL: a world with none), and those
// told in `before` that ended. `touched`: the entities whose own part of what the recipient sees differs. Both worlds
// the match's, or both one player's machine's. Leaves the thread reading `world`'s text
void purr_client_waits_compare(const purr_client_wait_game *g, const void *world, const void *before, purr_player_id recipient,
                               const purr_entity *touched, uint32_t touched_count, purr_client_waits *out);
void purr_client_waits_free(purr_client_waits *l);

// Adds each to the sum of its group of `count` (purr_client_sums, purr/session.h): its owner's, by the owner's name
void purr_client_waits_sum(const purr_client_wait_game *g, const purr_client_waits *l, uint64_t *of, uint32_t count);
// Leaves out what isn't in a group marked `apart`
void purr_client_waits_keep(const purr_client_wait_game *g, purr_client_waits *l, const uint8_t *apart, uint32_t groups);
// Whether the server has the wait at `row` of a machine's own run as that has it: one it tells `recipient` of, in a group
// whose sums were the same. `world` is in use (purr_client_wait_game.use)
bool purr_client_waits_agreed(const purr_client_wait_game *g, const void *world, uint32_t kind, uint32_t row, purr_player_id recipient,
                              const uint8_t *apart, uint32_t groups);
// Leaves out those the other world has as well, where they aren't told: a machine's own, which nothing sent replaces
void purr_client_waits_keep_told(purr_client_waits *l);

// The section, of the world they were compared in at its tick `now`: `whole` for one of a whole projection, whose every
// told wait it has
void purr_client_waits_put(const purr_client_wait_game *g, const void *world, purr_client_waits *l, purr_player_id recipient,
                           purr_writer *out, int32_t now, bool whole);
// ...taken into a player's world, whose clock, tick and entities are the ones the section came with. `whole`: a wait
// that could be told and isn't in it ends. `went`: what the rows say of when they last went on. False: the bytes
// aren't one, and the world is no world to keep
bool purr_client_waits_take(const purr_client_wait_game *g, void *world, purr_player_id recipient, purr_reader *in, int32_t now,
                            bool whole, uint32_t went);

// The handles of tasks in what a player is sent, each once. One whose task ended is told as well: the handle is in
// something they see, and what became of its task is in nothing else they're sent
typedef struct purr_client_handles {
    int64_t *items; // purr_task_handle_of
    uint32_t count, room;
    uint32_t *slots; // Open-addressed: a place in `items` plus one
    uint32_t slot_count;
} purr_client_handles;

void purr_client_handles_add(purr_client_handles *l, int64_t handle); // 0 is none
bool purr_client_handles_has(const purr_client_handles *l, int64_t handle);
void purr_client_handles_free(purr_client_handles *l);
// ...and those of the waits that are over, which their player may see end
void purr_client_waits_note_over(const purr_client_wait_game *g, const purr_client_waits *l, purr_client_handles *handles);

// How often each of a task's calls that make something had run, most of them none
void purr_client_waits_put_counts(purr_writer *out, const int64_t *counts, uint32_t count);
bool purr_client_waits_get_counts(purr_reader *in, int64_t *counts, uint32_t count);
