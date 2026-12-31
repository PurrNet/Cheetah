#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "purr/entity.h"
#include "purr/page.h"
#include "purr/table.h"

// The match's waiting tasks, found without looking at each. Generated code
// calls these.
//
// A world keeps its tasks in a table for each async function and handler, a
// row each (purr_task, then the task's frame): that is the match's state,
// hashed, packed and sent as it always was, and nothing here changes a byte
// of it. A tick's task pass has to find the tasks whose time has come and the
// ones whose owner is gone, and going through every row for that costs a
// world with ten thousand waiting tasks ten thousand looks a tick. So beside
// the tables the world keeps, as the entity table keeps its index and its
// orders, what says where to look:
//
// - the tasks to look at in the next pass (`soon`), in the order they started,
//   which is the pass's list as it stands: a task that goes on every tick
//   stays in it, and costs the pass nothing but its turn. A task whose time
//   comes at the pass after the next is there too, and is looked at once
//   before it is due, which costs less than a place in a tick's list;
// - the others by the tick they wait for, a list a tick (`buckets`), which
//   join the first when their tick comes;
// - each entity's tasks, found from the entity (`owners`), so an entity that
//   was destroyed ends its tasks without the pass asking every task whether
//   its owner is alive (the entity table says which entities went:
//   purr_entities_gone). A task joins its owner's the first time it waits
//   in a tick's list, and stays among them until it ends: one that has
//   only ever been among the tasks to look at is found there instead, by a
//   sign of its owner each of those carries, in a pass before which an
//   entity went. So a task that starts and ends within a tick or two never
//   costs a place in its owner's list, and one that waits is found from its
//   owner without being looked at. Counting or ending an entity's tasks
//   (purr_waits_count, purr_waits_owned) puts every task among its owner's,
//   and from then on each joins them as it starts;
// - the tasks whose handle was cancelled since the last pass (`stopped`), and
//   the ones ended outside a pass, whose rows the next one takes out (`left`).
//
// All of it follows from the tables, the entity table and the tick, and is
// made from them when a world has none (one that came as bytes: a late
// joiner's, a migration's, a reload's; a shard that sent tasks away; a world
// set back to an earlier tick): one look at every row, which is what every
// pass cost before. A snapshot shares its pages as it shares the tables'
// (purr_waits_copy), so a world set back to a snapshot has the snapshot's.
// None of it is in the world's hash or its bytes.
//
// What a pass does with it is what going through every row did, in the same
// order: the ended tasks by table and row, the due ones by the order they
// started, the rows taken out from each table's last row down. With
// PURR_TASKS_CHECK set in the environment to anything but nothing or 0, every
// pass also goes through every row and ends the program, saying which task,
// if the two disagree; and the match's handles' collector goes through the
// handles in a tick it would leave them, and ends the program if that frees
// anything (purr_task_match_collect, which asks this).
bool purr_tasks_checking(void);

#define PURR_TASK_DONE (-1) // It ended
#define PURR_TASK_GONE (-2) // What it needs is gone: it ends

// A task's row in its world's table, before its frame: when it started, and the
// tick (or frame) it looks again whether it can go on.
typedef struct purr_task {
    uint32_t order;       // When it started: tasks that go on together go in this order
    int32_t wake;         // When it looks again; PURR_TASK_DONE once it's done
    purr_entity owner;    // What started it, which it ends with; null for its world
    purr_entity scene;    // The scene what it spawns joins
    uint32_t owner_local; // Its owner is a local entity, not the match's
    // On the machine of a player some of the match is hidden from: the tick it last went on, or started in, times
    // PURR_TASK_DOUBTS, and how many times it went on in ticks that came out otherwise than the server's, with none
    // that came out the same since. 0 elsewhere
    uint32_t went;
} purr_task;
#define PURR_TASK_DOUBTS 4u
// The handle a kept task has in a match that hides state: the same on every machine that ran its start, or was told of it.
// `born` is the world's identity clock then, and `path` its cause
static inline int64_t purr_task_handle_of(const uint64_t born, const uint64_t path)
{
    uint64_t x = born * 0x9e3779b97f4a7c15ull ^ path;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    x = (x ^ (x >> 31)) & (uint64_t)INT64_MAX;
    return x ? (int64_t)x : 1;
}
_Static_assert(sizeof(purr_task) == 48, "purr_task has padding purrc didn't write out");

// A task by where it is: its table (the number generated code gives each async function and handler) and its row
typedef struct purr_task_at {
    uint32_t kind, row;
} purr_task_at;

// A task for a pass to look at: where it is, and when it started
typedef struct purr_wait_due {
    uint32_t kind, row;
    uint32_t order;
    uint32_t owner; // A sign of its owner, of a task its owner's tasks have not got yet; 0 otherwise. The runtime's own
} purr_wait_due;

// Whether a task was cancelled through its handle: generated code's, for a program that keeps handles
typedef bool purr_task_cancelled(const void *world, uint32_t kind, uint32_t row);

typedef struct purr_task_kind {
    size_t table;                // Where the world keeps the kind's purr_table
    const purr_columns *columns; // NULL: none of this kind waits in this world
} purr_task_kind;

// A game's match tasks, for the functions below: one of these for the program, whichever world they're handed
typedef struct purr_task_tables {
    const purr_task_kind *kinds;
    uint32_t count;
    size_t waits;                   // Where the world keeps its purr_waits
    size_t entities;                // ...and its purr_entities
    purr_task_cancelled *cancelled; // NULL: no task can be
} purr_task_tables;

typedef struct purr_waits {
    uint32_t built; // 0: nothing here says anything of the tables yet (purr_waits_pass makes it)
    int32_t passed; // The tick of the last pass
    // A task that waits for this tick or an earlier one is among the ones to look at: two ticks after `passed`, which
    // is the pass after the next
    uint32_t near;
    uint32_t kinds;
    purr_table *beside; // For each kind, a row for each of its table's rows (purr_task_beside)
    // The tasks the next pass looks at, in the order they started (purr_wait_due each): a page a snapshot shares,
    // written only when a task joins them or leaves
    purr_page *soon;
    uint32_t soon_count, soon_room;
    // ...and the ones that joined them since they were last put in order, as they came
    purr_wait_due *arrived;
    uint32_t arrived_count, arrived_room;
    uint32_t arrived_last;   // The order of the one that came last
    uint32_t arrived_sorted; // Each came after one that started before it
    uint32_t passing;        // A pass has `soon`, which stays where it is until the pass ends
    uint32_t placed;         // Each task in `soon` has its place there beside its row: for the rows this pass's end takes out
    uint32_t loose;          // Tasks with an owner whose tasks have not got them: each is among the ones to look at
    uint32_t eager;          // Every task joins its owner's as it starts: something counted or ended an entity's tasks
    uint32_t far_skipped;    // Far tasks were parked out of `soon` during prediction; reset if prediction tags change
    purr_wait_due *far_loose; // Loose far tasks parked out of `soon`, kept only so owner death can still end them
    uint32_t far_loose_count, far_loose_room;
    purr_page *buckets; // The ticks tasks wait for beyond `near`, each with its list: open-addressed by tick
    uint32_t bucket_count, bucket_room;
    purr_page **owners; // The entities that have tasks, each with its first: open-addressed by entity, in pages
    uint32_t owner_count, owner_room, owner_pages;
    // The tasks stopped since the last pass. Its own memory: whoever stops a task has the handles' store to itself
    // (the scheduler's rule for code that cancels), and may run beside a system that starts tasks, which writes
    // the rest
    purr_task_at *stopped;
    uint32_t stopped_count, stopped_room;
    // The tasks ended outside a pass (purr_waits_ended_early), whose rows the next pass takes out with its own
    purr_task_at *left;
    uint32_t left_count, left_room;
} purr_waits;

// Lets go of everything: what it says is made from the tables again at the next pass. For a world whose tables
// were written by something other than the functions here (a shard's tasks sent away). Never during a pass.
void purr_waits_free(purr_waits *x);

// For snapshots: `to` becomes `from`, sharing its pages.
void purr_waits_copy(purr_waits *to, const purr_waits *from);

// A task was started: its row was added to its table, with `order`, waiting for `wake`, for `owner`.
// `owner_alive` when the caller knows the owner is alive (it is the entity a system's row is of); otherwise the
// owner is asked, unless its tasks have others.
void purr_waits_started(void *world, const purr_task_tables *t, uint32_t kind, uint32_t row, uint32_t order, int32_t wake,
                        purr_entity owner, bool owner_alive);

// A waiting task's `wake` was set (an answer came for it): it waits for that tick now.
void purr_waits_woke(void *world, const purr_task_tables *t, uint32_t kind, uint32_t row);

// A task's handle was cancelled: the next pass ends it before any task goes on.
void purr_waits_stop(void *world, const purr_task_tables *t, uint32_t kind, uint32_t row);

// A task was ended outside a pass's own work (its frame let go of, its `wake` PURR_TASK_DONE): it waits for nothing
// and is none of its owner's any more, and the next pass's end takes its row out.
void purr_waits_ended_early(void *world, const purr_task_tables *t, uint32_t kind, uint32_t row);

// A pass at tick `now` begins. Gives the tasks that end before any goes on (their owner is gone, or they were
// stopped), by kind and row, and the tasks to look at, in the order they started: one of them that has ended since,
// or that waits for a tick after `now` (a second pass in one tick has those), is left as it is. Both stay as given
// until purr_waits_leaving. False when there is neither and no row to take out, and then the pass is over.
bool purr_waits_pass(void *world, const purr_task_tables *t, int32_t now, const purr_task_at **ending, uint32_t *ending_count,
                     const purr_wait_due **due, uint32_t *due_count);

// One of the pass's tasks is done with: it waits for `wake` now, or ended (`wake` below 0). `at` is its place among
// the ones the pass was given to look at, or PURR_WAIT_NONE for one of those it was given to end.
#define PURR_WAIT_NONE UINT32_MAX
void purr_waits_went_far(void *world, const purr_task_tables *t, uint32_t at, uint32_t kind, uint32_t row, uint32_t order,
                         int32_t wake);
static inline void purr_waits_went(void *world, const purr_task_tables *t, const uint32_t at, const uint32_t kind,
                                   const uint32_t row, const uint32_t order, const int32_t wake)
{
    const purr_waits *x = (const purr_waits *)(const void *)((const uint8_t *)world + t->waits);
    if ((uint32_t)wake <= x->near) return; // Due by the pass after the next: it stays where it is, among the ones to look at
    purr_waits_went_far(world, t, at, kind, row, order, wake);
}

// One of the pass's tasks belongs to a far entity during prediction: park it out of `soon` without touching its row.
void purr_waits_skip_far(void *world, const purr_task_tables *t, uint32_t at, uint32_t kind, uint32_t row, uint32_t order);

// The pass ends: gives its ended tasks, to take out of their tables, by kind and each kind's from its last row down.
// What purr_waits_pass gave is no longer good after it.
uint32_t purr_waits_leaving(void *world, const purr_task_tables *t, const purr_task_at **out);

// Takes an ended task's row out of its table, the last row taking its place (purr_table_remove_row), and what is
// kept beside it. For the rows purr_waits_leaving gave, in the order it gave them, before anything starts a task.
void purr_waits_remove(void *world, const purr_task_tables *t, uint32_t kind, uint32_t row);

// An entity's tasks of a kind, or of every kind (PURR_TASK_ANY), that have not ended and were not stopped: how many,
// and which, by kind and row (the list stays as given until the next call here on this thread). `tick` is the
// world's. The first call in a world puts every task among its owner's, one look at each of the ones to look at.
#define PURR_TASK_ANY UINT32_MAX
uint32_t purr_waits_count(void *world, const purr_task_tables *t, purr_entity owner, uint32_t kind, int32_t tick);
uint32_t purr_waits_owned(void *world, const purr_task_tables *t, purr_entity owner, uint32_t kind, int32_t tick,
                          const purr_task_at **out);

// For tests: how many times what is kept was made from the tables (since the program started, on every thread), and
// how many times tasks that were not in the order they started were put in it.
extern uint64_t purr_waits_made, purr_waits_sorted;
