#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "purr/entity.h"
#include "purr/profile.h"
#include "purr/table.h"

// Running a tick's systems on several threads, with the same results as on
// one.
//
// The threads are the platform layer's (purr_platform_jobs): all this needs
// is to run a function on each of them. A tick's systems become tasks: a
// system that splits its entities across threads has a task per chunk of
// them, any other one task. A system's tasks start once the systems it waits
// for are done (the schedule: see analyze_parallelism in purrc), with no
// barriers between stages. Each task records its structural changes and
// events in a queue of its own, and those go into the world's queue in the
// order one thread would have recorded them: system by system, entity by
// entity.
//
// Match spawns return their complete logical identity immediately. Split
// callers record keys privately; the join registers physical storage in source
// order before dependent systems run. No Entity or payload rewriting occurs.

struct purr_background;
typedef struct purr_jobs {
    void *self;
    uint32_t threads; // That can run work: the pool's, and the caller's
    // Runs work(context, thread) on the caller's thread, as thread 0, and on
    // each other thread (1 and up) that's free to join while it runs, and
    // returns once it has returned on every one. The work has to get done on
    // the caller's thread alone if no other joins. Never called with one
    // thread, which needs none.
    void (*run)(void *self, void (*work)(void *context, uint32_t thread), void *context);
    // Where ticks say how long each system took (purr/profile.h), from its
    // first task's start to its last task's end, or NULL: nothing is measured.
    // The host that wants it gives one (purr_platform_jobs_profile).
    purr_profile *profile;
    // For a pool whose threads can sleep, or NULL. While `run` runs, asks up to
    // `count` of the threads that aren't in the work to run it: there's
    // something for that many more to do. With it, the work returns on a
    // thread other than the caller's once that thread has found nothing to do
    // for a while, and the pool lets it sleep until it's asked again, so a
    // thread can run the work several times in one `run`. Without it, a thread
    // with nothing to do stays in the work, awake, until it's all done.
    void (*more)(void *self, uint32_t count);
    // As `run`, calling in at most `others` of the threads beside the caller's,
    // or NULL. For work that's known to be little, like hashing what a tick
    // changed: waking every thread of a pool for it costs the caller more than
    // the threads save, while two or three take most of it off the caller.
    void (*run_some)(void *self, uint32_t others, void (*work)(void *context, uint32_t thread), void *context);
    // Queues independent local work without blocking the caller. NULL where
    // background threads are unavailable. `help` executes one queued item.
    // Helpers take priority over ordinary jobs. help(self, true) runs only
    // loop helpers, so a full pool can finish nested loops without recursing
    // into another whole calculation.
    void (*background)(void *self, struct purr_background *job);
    bool (*help)(void *self, bool helpers_only);
    // Ticks time their systems and take each one's work from what its last
    // ticks took, where that's more than purrc reckons: costly rows go to
    // threads however few they are. A real pool says so. One a test counts
    // rounds or tasks with leaves it false, and gets purrc's reckoning alone,
    // the same on every run. Results are the same either way.
    bool timed;
    // For a pool with a thread to spare for it, or NULL. `lead` hands
    // work(context) to a thread of the pool's own, which isn't one of
    // `threads`, and returns at once: true once it's handed over, false when
    // it can't be, and the caller runs it itself. `led` returns once that
    // work has returned. One at a time: the next `lead` comes after `led`.
    // The work makes rounds as any caller does (`run`, as thread 0), while the
    // thread that handed it over goes on with something else: a match's tick
    // beside a frame's views (purr/session.h, purr_session_desc.alongside), or
    // the ticks a player who joins late missed (session_consensus.h).
    // A pool with it takes one caller's round at a time, whichever thread
    // asks: a round asked for while another is open runs on its caller's
    // thread alone, which every work allows.
    bool (*lead)(void *self, void (*work)(void *context), void *context);
    void (*led)(void *self);
    // For a pool whose threads can sleep, or NULL: how many callers want them
    // to stay awake for a while between rounds. An update of many short rounds
    // counts itself in for as long as it lasts (purr_jobs_awake): waking a
    // thread takes longer than such a round does. The pool's other callers
    // find its threads asleep as ever once it's over.
    uint32_t *awake;
} purr_jobs;

// purr_system_tasks.splits of a system that may leave a chunk alone (purr/rest.h): its chunks are never cut in pieces,
// as it asks that of a chunk, and a piece can't tell of the others
#define PURR_SPLITS_WHOLE 2u

// Counts the caller in or out of those that want the pool's threads awake. In
// and out come in pairs. Nothing for a pool that has no such count, or none.
static inline void purr_jobs_awake(const purr_jobs *jobs, const bool on)
{
    if (!jobs || !jobs->awake) return;
    if (on) __atomic_fetch_add(jobs->awake, 1u, __ATOMIC_RELAXED);
    else __atomic_fetch_sub(jobs->awake, 1u, __ATOMIC_RELAXED);
}

// A system, as the tick runs it: generated code has a table of them, in the
// tick's order.
typedef struct purr_system_tasks {
    // Its chunks this tick (at least 1), and roughly how much work they are:
    // the rows they go through, times what purrc reckons one costs, and its
    // parallel loops' steps. That tells whether there's enough to do for
    // threads to be worth it, and in how many pieces each chunk goes.
    uint32_t (*count)(const void *world, uint64_t *work);
    // Runs task `task` of `count * pieces`: chunk task / pieces, piece task %
    // pieces of its rows. A system that doesn't split its entities has one
    // task, in one piece; one with fewer chunks than there are threads gets
    // them in pieces, so a few heavy chunks still keep every thread busy.
    void (*run)(void *world, uint32_t task, uint32_t pieces);
    // Before its chunks run in more than one piece, once the systems it waits
    // for are done: the pages of what it changes made the world's to write,
    // since the pieces of one chunk write the same pages at once (see
    // purr_table_lanes_begin_pieces). NULL: it changes nothing.
    void (*own)(void *world);
    // After its chunks ran in more than one piece, before anything that waits
    // for it starts: what `own` began, ended (purr_table_lanes_end_pieces).
    // NULL: nothing to end.
    void (*done)(void *world);
    uint8_t splits;        // Its entities go across threads, a chunk (in pieces) a task; else it's one task, whatever its work
    uint32_t wait_count;
    const uint32_t *waits; // Systems before it in the tick that it waits for
    bool spawns;           // It reserves logical identities
    bool settles;          // Split keys register when its tasks join
    const char *name; // Its name in Purr, for the profile (purr_profile)
} purr_system_tasks;

// What the tick runs its systems with.
typedef struct purr_tick_systems {
    const purr_system_tasks *systems;
    uint32_t count;
    void (*prepare)(void *world); // On each thread, before its first task
    purr_queue *queue;            // The world's
    purr_entities *entities;      // The world's
} purr_tick_systems;

// Runs the tick's systems on `world`: on `jobs`' threads when there's enough
// to do, or else (and with no jobs) on this thread, in order. Either way, with
// the same results.
void purr_run_systems(void *world, const purr_tick_systems *tick, const purr_jobs *jobs);

// Runs a single spawning system serially on this thread, settling its reserved keys into `entities`
// after all of its tasks return (used by generated direct serial ticks for non-row-ordered spawners).
void purr_run_serial_system(void *world, const purr_system_tasks *system, purr_entities *entities);

// The queue code records into: the running task's own, on threads, or else
// `world`, the world's.
extern PURR_THREAD_LOCAL purr_queue *purr_task_queue; // The running task's own, on threads
static inline purr_queue *purr_recording(purr_queue *world)
{
    return purr_task_queue ? purr_task_queue : world;
}

// What the code running on this thread has spawned. An entity gets its row at the tick's end, so until then a look at one
// its own code made goes to the Spawn, in the queue: a run of code that can ask for one (purrc's made.h) says here
// where the queue ended as it started, and only what it queued since is looked through. Items stay where they are in a
// queue while code runs, so a pointer into one is good for as long as the run.
//
// What the run adds to an entity waits there the same way, and a look at it goes to the Add. A run that has queued many
// changes keeps the last one of each entity's component by hand (purr_made_note), so a loop that adds to thousands
// doesn't go through all of them for each.
typedef struct purr_made_run {
    struct purr_made_run *outer; // The run this one is inside of: a task's start, in the code that starts it
    const void *world;
    const purr_queue *queue;
    purr_queue_place from; // Where the run started
    purr_queue_place last; // The Spawn found last, which the next look starts from
    purr_queue_place noted; // How far its changes are noted, once `notes` is there
    struct purr_made_notes *notes;
} purr_made_run;

extern PURR_THREAD_LOCAL purr_made_run *purr_made_now;

static inline purr_made_run purr_made_begin(purr_made_run *run, const void *world, const purr_queue *queue)
{
    const purr_queue_place from = purr_queue_end(queue);
    *run = (purr_made_run){purr_made_now, world, queue, from, from, from, NULL};
    purr_made_now = run;
    return *run;
}

// The change of a component of an entity that a run noted last, or NULL
void purr_made_note(purr_made_run *run, purr_entity e, uint32_t component, void *change);
void *purr_made_noted(const purr_made_run *run, purr_entity e, uint32_t component);
void purr_made_forget(purr_made_run *run);

// However the run's code is left
static inline void purr_made_end(purr_made_run *run)
{
    purr_made_now = run->outer;
    if (run->notes) purr_made_forget(run);
}

// A system whose rows are independent of each other but queue changes (a Send, a Spawn, a Destroy; purrc's
// system_splits_in_order), run as one task: its rows go in the tables' order, a chunk after another as any
// system's, each noting what it queued, and what they queued is put in their entities' order at the end. The queue
// is the one that going through the entities in their order makes, without looking up where each one's row is. The
// keys they spawned go to the entities' table then as well, in that order: it decides their slots, which are hashed.
typedef struct purr_row_queued {
    purr_entity row;
    purr_queue_place from; // Its first item, and how many it queued
    uint32_t count;
    uint32_t keys_from, keys; // Of the keys kept, those it spawned (a Spawn queues what it makes, so its row is noted)
} purr_row_queued;

typedef struct purr_row_order {
    purr_queue queue;      // What the rows queue
    uint32_t seen;         // Items in it when the last row that queued was noted...
    purr_queue_place end;  // ...and where it ended
    bool in_order;         // The rows noted are in their entities' order
    purr_row_queued *rows; // Room for twice `room`: the second half is for sorting them
    uint32_t count, room;
    purr_queue *was;       // The thread's queue before (purr_task_queue)
} purr_row_order;

// This thread's, empty: until purr_row_order_end what the thread records goes to its queue.
purr_row_order *purr_row_order_begin(void);
// What the rows queued goes to the end of the task's queue, or of `world`, the world's, and what they spawned to `t`.
void purr_row_order_end(purr_row_order *o, purr_queue *world, purr_entities *t);
void purr_row_order_note(purr_row_order *o, purr_entity row);

// `row`'s code has run (`o` NULL in a task of several, which goes through its entities in their order).
static inline void purr_row_ran(purr_row_order *o, const purr_entity row)
{
    if (o && __builtin_expect(o->queue.count != o->seen, 0)) purr_row_order_note(o, row);
}

// A gathering system's log (purrc's gather_codegen.inc). A system that runs
// for each entity and changes a singleton only in statements nothing of its
// rows reads back (a count, a sum, a list it adds to) goes through its
// entities in runs on threads like any that queues changes: each run logs
// those statements instead of running them, a tag and the values they take
// from the row, and once the runs are done one thread runs the logs in the
// runs' order (purr_system_tasks.done), which is the entities' order. The
// singleton is changed exactly as one thread changes it, float sums included.
//
// purr_task_gather is the running task's log where its system's entities go
// in more than one piece, else NULL: the statements then run where they are.
// It's a thread's own, which costs a row more to read than a local does, so
// code that logs reads it once, before its rows, and hands the log to what
// it calls: each function below takes the log, and none reads the thread's
// (generated code: `purr_log`, a local of each function with a system's rows
// in it and a parameter of the system's code and of the functions it logs
// through). Handed NULL, each does nothing.
// purr_gather_push adds an entry (`size` bytes of `entry`, read back from 8
// bytes on, at a multiple of 8). purr_gather_row ends a row that logged
// anything, as an entry with tag 0 and no bytes. purr_gathered, in `done`,
// gives the logs of the system's tasks, in order.
//
// The logs' run shared out (purrc's gather_codegen.inc, "The log's run by
// share"). An entry that writes other entities' components (world.Edit,
// world.Set put off) changes nothing but those, so entries of different
// entities needn't wait for each other: only one entity's entries have an
// order, the rows'. Such an entry is pushed with a share, which its row works
// out from where its targets are stored (purr_gather_share: an archetype's
// chunk, whose pages a write may copy and replace, is all one share's), and
// goes into bytes of its share's own in the task's log, after the share's
// entries before it. Once the tasks are done, `done` asks purr_gather_shared
// whether the shares are worth the tick's threads: if so each share is a task
// of one purr_parallel_for, which goes through the tasks' logs in order for
// that share's entries alone (purr_gather_begin, purr_gather_next), and
// otherwise one thread goes through each task's log in turn, share after
// share (PURR_GATHER_ALL). Either way each entity's component goes through
// the same changes in the same order, so its bytes are the same.
// - Entries that keep one order among themselves (a singleton's, and their
//   rows' ends) are a share of their own, PURR_GATHER_ORDERED.
// - An entry whose targets are in two shares (PURR_GATHER_CROSSED) is no
//   share's. It goes into the log's own bytes, and so does every entry with
//   targets that its task pushes after it: those bytes are in the order
//   pushed, and are run after the task's shares, which were all pushed before
//   them. A log that has any keeps that tick's run on one thread.
// - A system whose every entry must run in the order pushed pushes with
//   purr_gather_push alone, or calls purr_gather_plain before code that pushes
//   with a share: its log is the bytes in the order pushed and nothing else.
#define PURR_GATHER_SHARES 64u                    // Shares that entries with targets go to
#define PURR_GATHER_ORDERED PURR_GATHER_SHARES    // ...and the share of entries in the rows' order
#define PURR_GATHER_LISTS (PURR_GATHER_SHARES + 1u)
#define PURR_GATHER_NOWHERE 0xFFFFFFFEu           // An entry none of whose targets is stored anywhere: it changes nothing
#define PURR_GATHER_CROSSED 0xFFFFFFFFu           // An entry whose targets are in different shares: its log runs in order
#define PURR_GATHER_ALL 0xFFFFFFFFu               // To purr_gather_begin: every entry of the log

typedef struct purr_gather_list {
    uint8_t *bytes; // A share's entries, as the log's own are, in the order they were pushed
    uint32_t used, room;
    uint32_t count; // ...and how many, rows' ends not counted
} purr_gather_list;

typedef struct purr_gather {
    uint8_t *bytes; // Entries: a uint32_t tag, a uint32_t size, then the size's bytes up to a multiple of 8
    uint32_t used, room;
    uint32_t open;  // Entries since the last row's end
    // By share, for a system whose entries are pushed with one (purr_gather_push_to)
    uint32_t ordered_open;   // Entries of PURR_GATHER_ORDERED since the last row's end
    uint32_t shared;         // Entries its lists have, all told
    uint32_t unshared;       // Not 0 once its entries with targets go into `bytes`, in the order pushed
    uint64_t has;            // The shares with targets that have entries, a bit each: nothing looks at the others
    purr_gather_list *lists; // PURR_GATHER_LISTS of them, once an entry was pushed with a share
} purr_gather;
extern PURR_THREAD_LOCAL purr_gather *purr_task_gather;
// Whether a row logs, as generated code asks it of the log it was handed, with
// the logging laid out as the way off the row's straight path. With no log
// the statement runs where it is, and the row is then the row of a system in
// order with one test of a register in it; with a log the row calls the log's
// functions, beside which a jump is nothing. (Measured under
// load: a
// row of one sine that changes a singleton twice was 1.5 to 1.8% over the
// same row in order with the two ways laid out as clang chose, and within
// 0.8% so; on two threads, four and the pool the two layouts are level.)
#define purr_logs(log) __builtin_expect((log) != NULL, 0)
void purr_gather_push(purr_gather *log, uint32_t tag, const void *entry, uint32_t size);
void purr_gather_row(purr_gather *log);
const purr_gather *purr_gathered(uint32_t *tasks);

// The share of an entry whose target is stored at `loc` (purr_entity_location, which is the same whenever it's
// asked while a tick's systems run: entities come, go and move at the tick's end). `shift` is the most rows a
// chunk has in any archetype, as a power of two, so a chunk is never in two shares. Chunks one after another are
// shares one after another, and so are archetypes' first chunks.
static inline uint32_t purr_gather_share(const purr_location loc, const uint32_t shift)
{
    if (loc.archetype == PURR_ARCHETYPE_NONE) return PURR_GATHER_NOWHERE;
    return (loc.archetype * 17u + (loc.row >> shift)) % PURR_GATHER_SHARES;
}

// ...and of one with another target too, whose share is `b`: the one share both are in, or PURR_GATHER_CROSSED
static inline uint32_t purr_gather_share_with(const uint32_t a, const uint32_t b)
{
    return a == PURR_GATHER_NOWHERE || a == b ? b : b == PURR_GATHER_NOWHERE ? a : PURR_GATHER_CROSSED;
}

// purr_gather_push, with the entry's share: one of the PURR_GATHER_SHARES, PURR_GATHER_ORDERED,
// PURR_GATHER_NOWHERE or PURR_GATHER_CROSSED.
void purr_gather_push_to_any(purr_gather *log, uint32_t tag, const void *entry, uint32_t size, uint32_t share);

// ...written here for the entry there's most of: one of a share with targets, into bytes its share's list has
// room for. A row that logs pays for it beside the place it looks up, so it's the few stores a known size makes it
// and no call. Whatever else (a list's first entry and each that grows it, an entry in the rows' order, one of no
// share or of two, a log in the order pushed) is purr_gather_push_to_any's, which does the same for these.
static inline void purr_gather_put_to(purr_gather *const log, const uint32_t tag, const void *entry, const uint32_t size,
                                      const uint32_t share)
{
    if (log && share < PURR_GATHER_SHARES && !log->unshared && log->lists) {
        purr_gather_list *const list = &log->lists[share];
        const uint32_t padded = (size + 7u) & ~7u;
        if (padded >= size && (uint64_t)list->used + 8u + padded <= list->room) {
            uint8_t *const at = list->bytes + list->used;
            const uint32_t head[2] = {tag, size};
            memcpy(at, head, sizeof head);
            if (size) memcpy(at + 8u, entry, size);
            if (padded > size) memset(at + 8u + size, 0, padded - size);
            list->used += 8u + padded;
            list->count += tag != 0u;
            log->shared += tag != 0u;
            log->has |= UINT64_C(1) << share;
            return;
        }
    }
    purr_gather_push_to_any(log, tag, entry, size, share);
}

// purr_gather_push_to is what generated code calls. A build may name a function of its own for it (a test's,
// which counts the entries and then calls purr_gather_put_to): that one is declared here.
#ifdef purr_gather_push_to
void purr_gather_push_to(purr_gather *log, uint32_t tag, const void *entry, uint32_t size, uint32_t share);
#else
#define purr_gather_push_to purr_gather_put_to
#endif

// From here on the log's entries with targets go into its own bytes, in the order pushed, whatever share they're
// pushed with: for a system whose log's run is in that order and no other, before it calls code that pushes with
// shares (a function another system's log is shared out through).
static inline void purr_gather_plain(purr_gather *const log)
{
    if (log) log->unshared |= 1u;
}

// What `done` runs a system's logs with, where their run is shared out
typedef struct purr_gather_run {
    void *world;
    const purr_gather *logs; // purr_gathered's
    uint32_t tasks;
    uint32_t count;          // Shares with entries: purr_parallel_for's tasks
    uint64_t cost;           // ...and its cost
    uint8_t share[PURR_GATHER_LISTS]; // Which share each task is, the one with most entries first
} purr_gather_run;

// Whether the logs' run is worth sharing out now: no log has entries in the order pushed, the tick has threads,
// and what the other threads could take off this one (every share but the biggest, and no more than the threads
// can have at once) is more work than calling them costs, an entry reckoned at `entry_cost` (purrc's reckoning of
// the statements it logs, as purr_system_tasks.count's work is). Fills `run`'s count, cost and shares. False:
// this thread runs every entry, a task's log after another (PURR_GATHER_ALL).
bool purr_gather_shared(purr_gather_run *run, uint32_t entry_cost);

// Going through a log: one share's entries, or all of it (PURR_GATHER_ALL): each share's with targets, then the
// log's own bytes, then PURR_GATHER_ORDERED's. purr_gather_next gives the next entry (its tag, its size, then its
// bytes), or NULL at the end; `ordered` then says whether the entry is one of PURR_GATHER_ORDERED's, which a
// row's end follows, or one that ends by itself.
typedef struct purr_gather_walk {
    const uint8_t *bytes;
    uint32_t next, end;
    const purr_gather *log; // All of it: the log whose parts these are; else NULL
    uint64_t left;          // ...its shares with targets still to come, a bit each
    uint32_t part;          // ...and what comes after them: 0 the log's own bytes, 1 PURR_GATHER_ORDERED's, 2 nothing
    bool ordered;
} purr_gather_walk;

static inline purr_gather_walk purr_gather_begin(const purr_gather *log, const uint32_t share)
{
    if (share == PURR_GATHER_ALL) return (purr_gather_walk){NULL, 0u, 0u, log, log->has, 0u, false};
    const purr_gather_list *list = log->lists ? &log->lists[share] : NULL;
    return (purr_gather_walk){list ? list->bytes : NULL, 0u, list ? list->used : 0u, NULL, 0u, 2u, share == PURR_GATHER_ORDERED};
}

static inline const uint8_t *purr_gather_next(purr_gather_walk *walk)
{
    while (walk->next >= walk->end) {
        const purr_gather *log = walk->log;
        if (!log) return NULL;
        if (walk->left) { // The least share left
            const purr_gather_list *list = &log->lists[__builtin_ctzll(walk->left)];
            walk->left &= walk->left - 1u;
            walk->bytes = list->bytes;
            walk->end = list->used;
        } else if (walk->part == 0u) { // The log's own, after its shares'
            walk->part = 1u;
            walk->bytes = log->bytes;
            walk->end = log->used;
        } else if (walk->part == 1u && log->lists) {
            walk->part = 2u;
            walk->bytes = log->lists[PURR_GATHER_ORDERED].bytes;
            walk->end = log->lists[PURR_GATHER_ORDERED].used;
            walk->ordered = true;
        } else {
            walk->log = NULL;
            return NULL;
        }
        walk->next = 0u;
    }
    const uint8_t *entry = walk->bytes + walk->next;
    uint32_t size;
    memcpy(&size, entry + 4u, sizeof size);
    walk->next += 8u + ((size + 7u) & ~7u);
    return entry;
}

// Unkeyed local/trusted-C allocation. Match code uses purr_new_entity_key.
// Records an already-final logical identity. Split systems register their
// keys in source order when joining; no temporary handles or rewrites exist.
purr_entity purr_new_entity_key(purr_entities *t, purr_entity key);
purr_entity purr_new_entity(purr_entities *t);
// Runs work(context, task) for every task from 0 to count - 1, and returns once
// they're all done: a parallel loop's steps (see purr/grid.h). While systems
// run on threads, the threads with nothing else to do help, when `cost` (the
// loop's work, as purrc reckons it) is worth it; anywhere else, and for a
// small loop, it runs them on this thread, in order. The tasks never depend on
// each other, so the result is the same either way.
void purr_parallel_for(uint32_t count, void (*work)(void *context, uint32_t task), void *context, uint64_t cost);

// Whether purr_parallel_for, asked now from this thread for `count` tasks
// reckoned at `cost`, would give any of them to another thread: its own
// tests, with nothing done. A foreach over a query's rows that purrc found
// could go through them at once asks before it makes anything for that
// (codegen.c's row loops), and is the plain loop when the answer is no. In a
// tick on threads the answer is of this moment: another loop can take the
// last place for one before this one asks for it, and purr_parallel_for then
// runs the tasks here, in order. No for a frame's loops (purr_loops_enter)
// and a worker's (purr/worker.h), whose threads aren't made ready for a
// tick's code: only a tick's code asks.
bool purr_loop_shared(uint32_t count, uint64_t cost);

// What the tasks of one purr_parallel_for record (purr_recording), put where
// the loop itself would have, in the tasks' order whichever threads ran them.
// purr_loop_sends_begin is called for `tasks` tasks before the loop, on its
// thread. Each task calls purr_loop_sends_task with its number before it
// records anything, and sets purr_task_queue back to what that gave once
// it's done. purr_loop_sends_end, after the loop and on its thread, puts
// what they recorded at the end of `into`, the loop's own purr_recording.
// The tasks one thread ran one after another recorded into one queue, and
// those the loop's own thread ran from task 0 on straight into `into`: a loop
// no other thread came to makes no queue, and copies nothing. A loop none of
// whose tasks records anything (a search's, which has the block to say which
// task ended it) may give NULL as `into`: nothing is read through it then.
typedef struct purr_loop_sends purr_loop_sends;
purr_loop_sends *purr_loop_sends_begin(uint32_t tasks);
purr_queue *purr_loop_sends_task(purr_loop_sends *sends, uint32_t task);
void purr_loop_sends_end(purr_loop_sends *sends, purr_queue *into);

// The entities such a loop's tasks spawn, made in the tasks' order. A task of
// a loop whose steps spawn calls purr_loop_keys_task after
// purr_loop_sends_task, and purr_loop_keys_done before it sets
// purr_task_queue back: between the two, purr_new_entity_key on its thread
// makes nothing in the entity table and keeps the key with the task's run.
// purr_loop_keys_end, after the loop, on its thread and before
// purr_loop_sends_end, hands every key to purr_new_entity_key as that thread
// has it then, in the tasks' order: the calls a loop that ran its tasks there
// one after another would have made, in their order. A key is its code's to
// work out (purrc's causal keys): nothing here chooses one.
void purr_loop_keys_task(purr_loop_sends *sends, uint32_t task);
void purr_loop_keys_done(purr_loop_sends *sends, uint32_t task);
void purr_loop_keys_end(purr_loop_sends *sends, purr_entities *t);

// A loop one of its tasks can end (a foreach's `break`): what counts is what
// the tasks up to the first that ended it did. A task that ends the loop says
// so with purr_loop_broke, having done what it does before it ends. A task
// asks purr_loop_skips as it starts: true once a task before it has ended the
// loop, and then it does nothing, and calls neither purr_loop_sends_task nor
// purr_loop_keys_task. purr_loop_ran, after the loop and before
// purr_loop_keys_end and purr_loop_sends_end, is how many tasks count, from
// task 0: all of them when none ended it. Those two leave out what the tasks
// past that recorded and spawned. A task that counts is never skipped: the
// first to end the loop is the least number given, and a task is skipped only
// for a lesser one.
void purr_loop_broke(purr_loop_sends *sends, uint32_t task);
bool purr_loop_skips(const purr_loop_sends *sends, uint32_t task);
uint32_t purr_loop_ran(const purr_loop_sends *sends);

// Such a loop is a search, and a search that finds its row early was a few
// rows of a foreach: it goes in order, as written, until the rows it has gone
// through are worth far more than calling a thread costs, then at once in
// windows of runs, with one thread more first and with every thread once
// what calling them all costs is within what the windows have saved and a
// small part of the rows gone through. So one that ends early costs what the
// foreach did, and one that ends in a window is behind the foreach by a small
// part of what the foreach took, at most. purr_loop_next, on the loop's
// thread with rows 0 to `at` done and none of them the loop's end (`count`
// rows in all, `per` to a run, a row reckoned at `step`), says what's next:
// 0, and the rows from `at` to `*to` go in order; or how many runs from row
// `at` go at once, to row `*to`, each a task of a block made for them
// (purr_loop_sends_begin), through purr_loop_window, which gives whether a
// task ended the loop. A window's task is never started once a task before
// it has ended the loop, and then no task after it is handed out. The search
// is the loop's own, zeroed before its first purr_loop_next. Which rows go
// in order and which at once is the pool's clock's to say where it has one
// (purr_jobs.timed), purrc's reckoning's otherwise: a row's result is the
// same either way.
//
// `memory` is what's remembered of the loop's runs from one to the next: a
// word of the game's own static memory, one for each place a search is
// written, zero when the program starts, or NULL for none. A search that has
// run long for some runs in a row is lent a call of every thread after its
// first run of rows, where it would have gone on in order (jobs.c has the
// rule). The word is this machine's: in no world, snapshot, hash or packed
// world, never sent, and whatever it holds decides only where the rows are
// cut, so no result. Only a pool with a clock reads or writes it.
typedef struct purr_loop_search {
    uint32_t phase;    // Where it is: not begun, the lead's first rows, the lead, windows, in order to the end
    uint32_t others;   // The threads its next window calls in, beside the loop's own
    uint32_t marked;   // Rows done when the clock was last read...
    uint32_t told;     // What this run has put in `memory`, and whether its window under way is a loan's
    uint64_t mark_ns;  // ...and what it read
    double row_ns;     // What a row takes in order, as measured or reckoned
    double saved_ns;   // What its windows took less than their rows would have in order
    double window_ns;  // ...and what the window under way would take in order
    double gone_ns;    // ...and the rows before it
    double lent_ns;    // What it may spend on its first call of threads beside that: a search that has run long
    uint64_t *memory;  // What's remembered of this loop's runs (above); NULL for nothing
} purr_loop_search;
uint32_t purr_loop_next(purr_loop_search *search, uint32_t at, uint32_t count, uint32_t per, uint64_t step, uint32_t *to);
bool purr_loop_window(purr_loop_search *search, purr_loop_sends *sends, uint32_t runs,
                      void (*work)(void *context, uint32_t task), void *context);

// For tests: with `on`, every search starts each of its runs with `word` put
// in its memory, whatever it remembered. What a search remembers decides no
// result, which a test shows by running a match with every word poisoned.
void purr_loop_memory_poison(bool on, uint64_t word);

// Outside a tick, a parallel loop on this thread takes `jobs`' threads when
// it's worth a round of theirs, from here to purr_loops_leave: a host calls
// these around a frame's views (purr/host.h), with nothing else making rounds
// on the pool meanwhile. NULL, or a pool of one thread, leaves the loops on
// this thread. A thread that joins runs the steps as it is: the steps' own
// code sets up what they read (a view's does, purrc's gen_par_local_use; a
// loop of code that doesn't tells purr_parallel_for it has no work to share).
// Gives what was set before, for leave. It's this copy of the engine's: a host
// calls them through its game's (purr/engine.h).
const purr_jobs *purr_loops_enter(const purr_jobs *jobs);
void purr_loops_leave(const purr_jobs *previous);

// For C that keeps state of its own which both a tick's code and local code use (views and local handlers), as a
// physics library's world is asked by both. Where a host runs ticks beside its frames
// (purr_session_desc.alongside), or a player who joins a match with no host runs the ticks they missed, a tick can
// be running on other threads when local code calls in.
// purr_ticks_settle, called first, returns once that tick has run: at once on a thread no tick was handed over
// from (the tick's own threads among them), and with none running. No tick starts beside the thread it returns
// on until that thread's frame is over, so what follows it there has the state to itself and the tick's threads,
// which are done.
void purr_ticks_settle(void);
// For what hands ticks to `jobs`' leading thread (a session), on the thread it does so from: *done becomes nonzero,
// atomically, as the last the work does. For more than one tick, `stop` isn't NULL: *stop becomes nonzero, atomically,
// where somebody needs the state, and the work returns after the tick it's in. All three stay where they are until
// purr_tick_ended, called on that thread with the same `jobs` and `done`, which returns once the work has.
// They're the game's own copy of the engine's: a session calls them through it (purr/engine.h).
void purr_tick_beside(const purr_jobs *jobs, const uint32_t *done, uint32_t *stop);
void purr_tick_ended(const purr_jobs *jobs, const uint32_t *done);

// Jobs, for C that shares its own work out: a library with a task interface
// of its own (a physics solver's start and finish), which a loop that returns
// once it's done can't serve. Called from a system, or from what it calls.
//
// purr_job_start hands work(context) to another of the tick's threads and
// returns at once; purr_job_wait returns once it has run. A task nobody took
// by the time it's waited for runs there, so every task runs exactly once
// whatever the threads are doing, and with no other thread (a tick on one
// thread, a page without threads, code outside a tick) it runs inside
// purr_job_start, which then returns 0: nothing to wait for. Every task that
// was started is waited for, by the thread that started it, before the code
// that started it returns.
//
// purrc can't tell how much work C is, so a tick whose C started tasks runs on
// threads the next time, whatever its systems look like, for as long as its C
// goes on starting them: C that has little to do should start none.
//
// Tasks are the caller's to keep in step, as everything C does on threads is:
// they have to come out the same however many threads take them.
typedef uint32_t purr_job;
purr_job purr_job_start(void (*work)(void *context), void *context);
void purr_job_wait(purr_job job);

// The threads the running tick can have at work at once, the caller's
// included: 1 with no pool, and outside a tick. What a library sizes its
// workers by.
uint32_t purr_job_threads(void);

// For tasks that wait for each other inside their work, as a solver's workers
// wait for each stage it gives them. Such a wait is a loop, since it's mostly
// shorter than a sleep and a wake, with the CPU's pause in it and, after a
// while, the system's yield, which lets a thread with work have the core. The
// web has neither: a loop there holds its core for as long as it goes on, and
// with a thread on every core that keeps a thread with work off one. So a
// wait that has gone on long sleeps instead, where it has to.
//
// purr_job_sleep(word, seen) sleeps until purr_job_wake(word), unless *word
// isn't `seen` any more as it's called, and returns true. Where the thread
// can't sleep (a page's own), or needn't, as the pause and the yield are
// there (everywhere but the web), it returns false at once, and the caller
// goes on with its loop. Whoever changes the word calls purr_job_wake after:
// it costs a comparison while nobody sleeps. The word is 4 bytes that stay
// where they are while anyone may sleep on them.
bool purr_job_sleep(const uint32_t *word, uint32_t seen);
void purr_job_wake(const uint32_t *word);
