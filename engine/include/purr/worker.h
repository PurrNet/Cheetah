#pragma once

#include "purr/jobs.h"

// A submitted item remains alive until done is acquired. The provider publishes
// done only after work has returned, so game code can then be unloaded safely.
typedef struct purr_background {
    struct purr_background *next;
    void (*work)(void *context);
    void *context;
    uint32_t done;
    bool helper;
} purr_background;

typedef struct purr_workers purr_workers;

// Admission limits for generated local workers. Zero members select defaults:
// 64 pending invocations, 64 MiB of retained captures, 4 MiB transferred/frame.
// The first two are for each priority apart (purr_worker_reserve_at).
// Byte limits are soft: the operation crossing one finishes, then further work
// waits. A single large input/result can exceed them, including on threadless hosts.
typedef struct purr_worker_limits {
    uint32_t pending;
    uint64_t capture_bytes, transfer_bytes;
} purr_worker_limits;

void purr_workers_frame(purr_workers **workers, const purr_worker_limits *limits, purr_profile *profile);
// Reserve before evaluating arguments. A zero ticket asks the task to retry on
// a later frame. Reservations are owned/forgotten exactly like submitted work.
uint32_t purr_worker_reserve(purr_workers **workers, const purr_jobs *jobs);
bool purr_worker_can_reserve(const purr_workers *workers);
// An invocation's priority (Purr's WorkerPriority, by its members' numbers; any other number is normal). It says
// which queued calculation a provider's free thread gets: the most urgent level's oldest, and after 4 starts of
// more urgent work a waiting normal one, after 16 a background one, so nothing waits for ever. A group hands a
// provider as many calculations as it has threads beside the caller's (one at least) and keeps the rest in its
// queues. Work a provider has is never interrupted. Each priority is admitted by what's pending and captured of
// its own, so none keeps another waiting for room: the limits are normal work's, urgent work has as much again
// and background work half as much (a group can so hold two and a half times its limits, with all three). The
// frame's transfer limit is one for all. The functions above are these with PURR_WORKER_NORMAL.
enum { PURR_WORKER_NORMAL = 0, PURR_WORKER_URGENT = 1, PURR_WORKER_BACKGROUND = 2 };
uint32_t purr_worker_reserve_at(purr_workers **workers, const purr_jobs *jobs, uint32_t priority);
bool purr_worker_can_reserve_at(const purr_workers *workers, uint32_t priority);
void purr_worker_submit(purr_workers *workers, uint32_t ticket, void (*work)(void *),
                        void (*release)(void *), void *context, uint64_t capture_bytes);
bool purr_worker_transfer_ready(const purr_workers *workers);
uint64_t purr_worker_transfer_begin(const purr_workers *workers);
void purr_worker_transferred(purr_workers *workers, uint64_t bytes, uint64_t began_ns, bool result);

// Frame-thread operations. Captures and results belong to context; release runs
// on the frame thread, after the provider has finished using it.
uint32_t purr_worker_start(purr_workers **workers, const purr_jobs *jobs,
                           void (*work)(void *), void (*release)(void *), void *context);
void *purr_worker_poll(purr_workers *workers, uint32_t ticket);
void purr_worker_forget(purr_workers *workers, uint32_t ticket);
// Gives a reserved or submitted invocation another priority. One still waiting for a thread joins the end of that
// priority's queue, and is counted with it for admission; one a provider has, or that ended, is only counted there.
void purr_worker_priority(purr_workers *workers, uint32_t ticket, uint32_t priority);
// For what keeps a ticket outside the group's own state (another program's, purr/embed.h): which group this is, of
// all the process made (never 0; 0 for NULL), since a ticket is one group's alone and a group made again counts its
// tickets from the start; and whether the group has the ticket, reserved or submitted and not forgotten.
uint64_t purr_workers_serial(const purr_workers *workers);
bool purr_worker_known(const purr_workers *workers, uint32_t ticket);
void purr_workers_collect(purr_workers *workers);
void purr_workers_free(purr_workers *workers);

// Safe points in generated CPU code. False outside a local worker; shared by
// all of a worker's loop helpers. C finishes its current call normally.
bool purr_worker_cancelled(void);
// The calculation this thread is on (NULL: none), and `work` run here as a part of it, by the copy of the engine
// this is (purr/engine.h): the group's copy has the calculation on the thread, and a game in a library of its own
// has its code see through another whether it was cancelled, and share its loops out as a worker's.
const void *purr_worker_current(void);
void purr_worker_continue(const void *worker, void (*work)(void *context), void *context);

// A worker's parallel loops share its provider and private heaps. A loop's
// captures must contain no references to another thread's scratch area.
const purr_jobs *purr_worker_enter(const purr_jobs *jobs);
void purr_worker_leave(const purr_jobs *previous);
bool purr_worker_parallel(uint32_t count, void (*work)(void *, uint32_t), void *context, uint64_t cost);
