#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/time.h"

// A complete diagnostic identity. Generated declarations supply their Purr
// location; code without a location leaves file NULL and line/column zero.
// Strings are borrowed unless the containing API says it copies them.
typedef struct purr_profile_source {
    const char *name;
    const char *file;
    uint32_t line;
    uint32_t column;
} purr_profile_source;

// Profiling: how long a tick's systems and a frame's views take, for a host
// that reports it (the standard host's --profile, purr/profile_report.h). The
// host gives one to what ticks run on (purr_jobs.profile) and to what its
// views run with (purr_views.profile), and ticks and frames fill it. Without
// one, nothing is measured, and nothing reads the clock.
//
// Each time is the last one measured, and a total since the profile was last
// cleared, so a host shows them over as many ticks and frames as it likes.
// The measurement counters survive a clear: independent readers can average
// the same profile over different intervals without clearing each other's data.
// Names are copied, as a game's code may be swapped out under `purr run`
// between a tick and a frame that shows them.
#define PURR_PROFILE_NAME 48
typedef struct purr_profile_time {
    char name[PURR_PROFILE_NAME];
    double ms;    // The last time it ran
    double total; // ...and every time since the profile was cleared, in milliseconds
    double measured_ms;    // Every measurement of this name, independent of clears
    uint64_t measurements; // ...and how many, including ones below the clock's resolution
    purr_profile_source source; // Owned, untruncated identity and source location
    uint64_t revision; // Changes when this row's identity/counters are replaced
} purr_profile_time;

typedef struct purr_profile_times {
    purr_profile_time *items;
    uint32_t count;
    uint32_t room;
    uint64_t revision; // Changes when a new declaration table replaces the rows
} purr_profile_times;

// A zeroed one is ready to use.
typedef struct purr_profile {
    // A tick's systems, in the tick's order: each from its first task's start
    // to its last task's end, so systems that ran at the same time on several
    // threads add up to more than the tick took.
    purr_profile_times systems;
    purr_profile_times views; // A frame's views, in the frame's order
    // Local worker queue delay and elapsed computation, published on the frame
    // thread after provider completion. These intervals can overlap each other
    // and frames; they are not parts to add to a frame's time.
    purr_profile_times workers;
    uint64_t worker_runs; // Completed measured calculations since clear
    // Since it was cleared:
    uint32_t ticks;    // Ticks that ran
    double systems_ms; // ...their systems, all together
    double changes_ms; // ...and what follows them in a tick: structural changes, events' handlers and tasks
    // ...and among those ticks, the ones a client ran again after a correction (a guess that went otherwise): the tick
    // the server's word was of, and the predicted ones after it. And what they took, systems and what follows them
    // together. The rest ran once each, as many a second as the match has ticks
    uint32_t ticks_again;
    double again_ms;
    // ...and what the corrections took whole, those ticks in it: finding the world to start from, copying it, checking
    // it. Counted once for each moment the client was updated at that ran a tick again, however many ticks it ran
    uint32_t rollbacks;
    double rollback_ms;
    // Set while the ticks that run are run again: a client's rollback sets it around them (purr/session.h)
    bool again;
} purr_profile;

// The totals start over, and the ticks' count.
void purr_profile_clear(purr_profile *p);

// What `from`'s ticks measured since the last time goes into `to`, as if they
// had filled it themselves, and `from` starts over: for ticks that run on
// another thread than the one that reads `to` (a tick beside a frame's views),
// filled apart and taken once that thread is done.
void purr_profile_take_ticks(purr_profile *to, purr_profile *from);

// Lets its memory go: it's zeroed, and ready to use again.
void purr_profile_free(purr_profile *p);

// ---------------------------------------------------------------------------
// For what fills one: ticks (purr/jobs.h) and generated code

// The clock, where there's a profile, and 0 without one.
static inline uint64_t purr_profile_now(const purr_profile *p)
{
    return p ? purr_time_now_ns() : 0u;
}

// `times` has `count` of them from now on. Another count than it had is
// another build of the game: what it had goes.
void purr_profile_count(purr_profile_times *times, uint32_t count);

// Registers the declarations in execution order, copying their identities and
// locations. Changed identities/locations start their measurements over.
void purr_profile_sources(purr_profile_times *times, uint32_t count, const purr_profile_source *sources);

// The one at `index`, named `name`, ran from `from_ns` to `to_ns`. Under
// another name than it had, it starts over.
void purr_profile_add(purr_profile_times *times, uint32_t index, const char *name, uint64_t from_ns, uint64_t to_ns);

// A tick ran: its systems from `began_ns` to `systems_done_ns`, and the rest
// of it from then until now.
void purr_profile_tick(purr_profile *p, uint64_t began_ns, uint64_t systems_done_ns);

// Part of a client's rollback ran from `began_ns` until now, its ticks in it. `first` where it's the first part of
// that rollback: the ones after it are the same rollback's.
void purr_profile_rollback(purr_profile *p, uint64_t began_ns, bool first);

// View `index` of a frame's `count`, named `name`, ran from `began_ns` until
// now. Returns now: when the next one begins.
uint64_t purr_profile_view(purr_profile *p, uint32_t index, uint32_t count, const char *name, uint64_t began_ns);
