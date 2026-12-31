#pragma once

// A match's ticks, recorded, kept and shown again: a debugger's (Unity's time
// travel, purr/embed.h). It keeps what went into every tick from where it
// started (the server's journal records: inputs, joins and leaves, commands)
// and the worlds of the latest ticks, so any of those shows at once and any
// tick since the start can be made again by replaying it (and the worlds a
// debugger made the match go back to, purr_timeline_cut). As bytes, a
// recording replays on another machine bit for bit, each tick's world checked
// against the hash the server's had, which tells where a build that changed
// first goes otherwise.
//
// Tick n here is the world after n ticks: the tick that made it is the
// record of tick n - 1 (purr_server_desc.journal).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "purr/layout.h"
#include "purr/session.h"

typedef struct purr_timeline purr_timeline;

typedef struct purr_timeline_desc {
    const purr_game *game;
    uint32_t keep;         // Ticks whose worlds it keeps to show at once: 0 for 600
    const purr_jobs *jobs; // Threads to replay ticks on, or NULL: this one
    // The game's data layout as purrc describes it (purr_host_game.layout), or
    // NULL. With it, a recording saved says the layout it was recorded with,
    // and one a build of another layout saved loads (purr_timeline_load).
    const purr_layout *layout;
} purr_timeline_desc;

purr_timeline *purr_timeline_create(const purr_timeline_desc *desc);
// Lets go of its worlds: before the code of the game that made them goes.
void purr_timeline_destroy(purr_timeline *t);

// Recording a match (purr_session_recorder): from `world` (copied), as it is
// after `tick` ticks, everything before it let go...
void purr_timeline_begin(purr_timeline *t, const void *world, uint32_t tick);
// ...and each tick after it: its journal record and the world after it. A
// record that isn't the server's next tick's is left out.
void purr_timeline_tick(purr_timeline *t, uint32_t tick, const uint8_t *record, uint32_t size, const void *world);
// Following a match another machine runs, which has no journal here: the
// world after `tick` ticks as this machine had it confirmed (copied), with
// what the tick that made it sent for local handlers (copied; or NULL). Its
// worlds are kept as a recorded match's latest are, and that's all it has:
// it starts at the first tick it keeps, nothing before can be made again,
// and it can't be cut or saved. A tick that isn't the one after its last
// starts it over from there.
void purr_timeline_follow(purr_timeline *t, uint32_t tick, const void *world, const purr_event_log *heard);
// ...and, of a sharded match, the worlds a frame's views read beside that one at
// `tick` (purr_session_recorder.beside: copied), which must be the tick last
// followed.
void purr_timeline_follow_beside(purr_timeline *t, uint32_t tick, uint32_t count, const void *const *worlds,
                                 const uint32_t *shards);
// The worlds kept beside the one of `tick`, up to `capacity` of them, with
// which shard each is: how many. Theirs until the next call that makes or
// follows a tick.
uint32_t purr_timeline_beside(const purr_timeline *t, uint32_t tick, const void **worlds, uint32_t *shards,
                              uint32_t capacity);
// Whether it follows a match (purr_timeline_follow) rather than records one.
bool purr_timeline_follows(const purr_timeline *t);
// The recorder that does all three, for purr_session_record.
purr_session_recorder purr_timeline_recorder(purr_timeline *t);

// A build of the same data layout runs the game from now on (a hot reload):
// its worlds are that build's to show, free and replay.
void purr_timeline_set_game(purr_timeline *t, const purr_game *game);
// ...and its description of that layout is the one to say from now on (the
// old build's goes with its code), or NULL for none.
void purr_timeline_set_layout(purr_timeline *t, const purr_layout *layout);

bool purr_timeline_started(const purr_timeline *t);
uint32_t purr_timeline_first(const purr_timeline *t); // The tick it starts at
uint32_t purr_timeline_last(const purr_timeline *t);  // The last tick it has a record of
uint32_t purr_timeline_kept(const purr_timeline *t);  // The first of the ticks it keeps worlds of, up to the last made
uint32_t purr_timeline_made(const purr_timeline *t);  // The last tick whose world it has made: the last, recording

// The world after `tick` ticks, from first to last: one it keeps, or made
// again by replaying the ticks before it, each checked (purr_timeline_check_of).
// Its until the next call; NULL outside them, or past a tick this build can't
// replay.
const void *purr_timeline_world(purr_timeline *t, uint32_t tick);

// The journal record of the tick that made the world after `tick` ticks
// (purr_server_desc.journal), with its size: the timeline's, until the next
// call that changes it. NULL for its first tick, one outside it, and a match
// followed, which has none.
const uint8_t *purr_timeline_record(const purr_timeline *t, uint32_t tick, uint32_t *size);

// What the tick that made the world after `tick` ticks sent for the game's
// local handlers (purr/events.h), put at the end of `heard`: that tick run
// again from the world before it, as the machine that ran the match heard it,
// for a debugger's frames to hear a tick they show. A world
// purr_timeline_world gave before is no longer the caller's. False, with
// nothing more in `heard`, for its first tick (no tick it has made that
// world), one outside it, or one this build can't replay. A match followed
// says what it was told the tick sent (purr_timeline_follow).
bool purr_timeline_heard(purr_timeline *t, uint32_t tick, purr_event_log *heard);

// What replaying found: every tick to `checked` made the world the server's
// had, or the first that didn't, `differs` (its world's hash `got`, the
// server's `expected`), and the first this build couldn't replay at all,
// `unreadable`; 0 for none.
typedef struct purr_timeline_check {
    uint32_t checked;
    uint32_t differs;
    uint32_t unreadable;
    uint64_t expected, got;
} purr_timeline_check;

void purr_timeline_check_of(const purr_timeline *t, purr_timeline_check *out);

// A desync check of a match this machine runs: a world of its own made again from the records, tick
// by tick, each checked against the hash the server's world had. A tick whose world came out otherwise is a
// nondeterminism of this build: the game read something besides its world and its inputs (a C static, the clock, an
// uninitialized byte, an order of threads). `out->tick` is that tick (0 for none found), with the replayed world and
// the match's at that tick (NULL where it isn't kept any more), the timeline's until the next call, which goes on
// from the match's world. Replays up to `budget` ticks, from where the last call stopped (the start, the first time):
// how many it did. Nothing for a match it follows or a recording of another layout.
typedef struct purr_timeline_mismatch {
    uint32_t tick;
    uint64_t expected, got; // The world's hash as the server had it, and as it came out again
    const void *replayed;
    const void *played;
} purr_timeline_mismatch;

uint32_t purr_timeline_verify(purr_timeline *t, uint32_t budget, purr_timeline_mismatch *out);

// The match went back to tick `tick` and goes on from `world` there
// (purr_session_rewind's: the world after `tick` ticks with the match's
// commands as they were): the ticks after it are let go, `world` is kept as
// tick `tick`'s, and the next record, whichever server tick it's of, is the
// next tick's. Where `world` isn't what replaying makes of that tick, the
// recording says so, so a replay jumps there too. False, changing nothing,
// for a tick outside it.
bool purr_timeline_cut(purr_timeline *t, uint32_t tick, const void *world);

// As bytes, to free(), with what the machine that recorded it says of itself:
// its matches' tick rate and its player (purr_player_id.id, 0 for none), and,
// with a layout (purr_timeline_desc.layout), that layout and its worlds as
// the layout has them, so a build laid out otherwise can replay it. NULL
// before it's started, for a match followed, for a recording of another
// layout carried over (purr_timeline_load: what it would check ticks against
// is that layout's), or without the memory.
uint8_t *purr_timeline_save(purr_timeline *t, uint32_t tick_rate, uint32_t player, uint32_t *size);

typedef struct purr_timeline_about {
    uint32_t tick_rate;
    uint32_t player;
    bool other_build; // Recorded by a build whose simulation was another (purr_game.simulation): its ticks may go otherwise
    // Recorded by a build whose data was laid out otherwise: its worlds were
    // carried over by name (purr/migrate.h), losing what doesn't carry
    // (fields whose type changed to one they don't convert to; entities with
    // no storage left; tasks whose code changed), and its ticks run with this
    // build's code with nothing to check them against (their hashes are of
    // worlds laid out the old way: purr_timeline_check stays at its start)
    bool other_layout;
    uint32_t fields_reset, entities_dropped, tasks_dropped;
    char gone_named[160]; // ...and what its first world showed that this build hasn't (purr_migration.gone_named)
    // Written as its match ran (purr/recording.h) and never closed: its host
    // stopped, or is still writing it. It has every tick written whole.
    bool unfinished;
} purr_timeline_about;

// A recording saved by purr_timeline_save, or written as its match ran
// (purr/recording.h), to replay with `desc`'s game. A
// build of the data layout it was recorded with replays it bit for bit. A
// build of another layout replays it too where the recording says its layout
// and `desc` has this build's (`about->other_layout`): its first world and
// the worlds it goes back to are carried over by name, as a hot reload
// carries a match, and each tick's input, joins, leaves and commands go into
// this build's tick as they were; a tick whose input or commands this build
// lays out otherwise can't be run, and is where it stops (`unreadable`).
// NULL, saying why into `why`, for bytes that aren't one, a world that can't
// be carried over, or another layout's recording with no layout to go by.
purr_timeline *purr_timeline_load(const purr_timeline_desc *desc, const uint8_t *data, size_t size, purr_timeline_about *about,
                                  char *why, size_t why_size);
