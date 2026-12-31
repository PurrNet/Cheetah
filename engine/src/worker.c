#include "purr/worker.h"

#include <stdlib.h>

#include "purr/page.h"
#include "purr/store.h"
#include "purr/text.h"
#include "purr/time.h"

typedef struct worker_item {
    purr_background job;
    struct worker_item *next, *previous, *hash_next, *retired_next;
    void (*work)(void *);
    void (*release)(void *);
    void *context;
    uint32_t ticket;
    uint32_t forgotten;
    bool submitted;         // Given to a provider, or run where it was polled
    bool queued;            // Given to a provider: the group hands it over in its turn
    bool waiting;           // In its level's queue, not handed over yet: under the group's lock
    uint8_t level;          // 0 urgent, 1 normal, 2 background
    struct worker_item *wait_next, *wait_previous;
    bool measured, recorded;
    uint64_t queued_ns, began_ns, ended_ns;
    uint64_t capture_bytes;
    struct purr_workers *group;
    const purr_jobs *jobs;
} worker_item;

// Work a provider hasn't been handed yet, a queue for each priority, oldest first. `passed` counts the starts of
// more urgent work since this level's oldest began to wait, or since its last start.
enum { LEVELS = 3 };
typedef struct worker_queue {
    worker_item *first, *last;
    uint32_t passed;
} worker_queue;

// After this many starts of more urgent work, a level's oldest starts next: nothing waits for ever. Under a
// steady stream of urgent work, every fifth start is a normal calculation and every seventeenth a background one.
static const uint32_t level_turn[LEVELS] = {0u, 4u, 16u};

struct purr_workers {
    // The lock is for what follows it down to the queues, which the provider's threads share: one hands over
    // the group's next calculation as its own ends. Everything else is the frame thread's.
    uint32_t lock;
    uint32_t flying, most; // Calculations the provider has and hasn't finished, and how many it's given at once
    bool closing;
    purr_scratch_cache scratch; // One spare for the whole group, released even if the host pool outlives the game
    worker_queue waiting[LEVELS];
    worker_item *items;
    worker_item *retired;
    worker_item **buckets;
    uint32_t next, count, room;
    purr_worker_limits limits;
    uint64_t capture_bytes, transferred;
    // Admission is each level's own: what's pending of it, and the captures kept for it
    uint32_t level_count[LEVELS];
    uint64_t level_bytes[LEVELS];
    purr_profile *profile;
    uint64_t serial; // Which group this is, of all the process made: never 0
};

static uint64_t groups_made;

static purr_workers *make_group(void)
{
    purr_workers *w = purr_alloc_zeroed(1, sizeof *w);
    w->serial = __atomic_add_fetch(&groups_made, 1u, __ATOMIC_RELAXED);
    return w;
}

uint64_t purr_workers_serial(const purr_workers *w) { return w ? w->serial : 0u; }

static PURR_THREAD_LOCAL const purr_jobs *worker_jobs;
static PURR_THREAD_LOCAL const worker_item *current_worker;

bool purr_worker_cancelled(void)
{
    return current_worker && __atomic_load_n(&current_worker->forgotten, __ATOMIC_ACQUIRE);
}

const purr_jobs *purr_worker_enter(const purr_jobs *jobs)
{
    const purr_jobs *previous = worker_jobs;
    worker_jobs = jobs;
    return previous;
}
void purr_worker_leave(const purr_jobs *previous) { worker_jobs = previous; }

const void *purr_worker_current(void) { return current_worker; }

void purr_worker_continue(const void *worker, void (*work)(void *), void *context)
{
    const worker_item *previous = current_worker;
    if (previous == worker) { // This copy has the calculation on the thread itself (worker_run)
        work(context);
        return;
    }
    const uint64_t mark = purr_scratch_mark();
    current_worker = worker;
    work(context);
    current_worker = previous;
    // (None of this copy's stays with a pool's thread, as worker_run leaves none)
    if (!mark) purr_scratch_free();
    else purr_scratch_reset(mark);
}

static void acquire(purr_workers *w)
{
    while (__atomic_exchange_n(&w->lock, 1u, __ATOMIC_ACQUIRE)) {
    }
}
static void let_go(purr_workers *w) { __atomic_store_n(&w->lock, 0u, __ATOMIC_RELEASE); }

static uint8_t level_of(const uint32_t priority)
{
    return priority == PURR_WORKER_URGENT ? 0u : priority == PURR_WORKER_BACKGROUND ? 2u : 1u;
}

// Under the lock.
static void unlink_waiting(purr_workers *w, worker_item *p)
{
    worker_queue *q = &w->waiting[p->level];
    if (p->wait_previous) p->wait_previous->wait_next = p->wait_next;
    else q->first = p->wait_next;
    if (p->wait_next) p->wait_next->wait_previous = p->wait_previous;
    else q->last = p->wait_previous;
    p->wait_next = p->wait_previous = NULL;
    p->waiting = false;
    if (!q->first) q->passed = 0; // Nobody of this level has waited through anything
}

// Under the lock: the calculation the provider gets next, counted as its own, or NULL while it has as many as
// it runs at once. The most urgent level's oldest, but a level whose oldest has waited through its turn of more
// urgent starts goes first, the least urgent such level before the others. Priority is read here alone: work
// the provider has is never interrupted or passed.
static worker_item *hand_over(purr_workers *w)
{
    if (w->closing || w->flying >= w->most) return NULL;
    int pick = -1;
    for (int l = LEVELS - 1; l > 0 && pick < 0; l--)
        if (w->waiting[l].first && w->waiting[l].passed >= level_turn[l]) pick = l;
    for (int l = 0; l < LEVELS && pick < 0; l++)
        if (w->waiting[l].first) pick = l;
    if (pick < 0) return NULL;
    for (int l = pick + 1; l < LEVELS; l++)
        if (w->waiting[l].first) w->waiting[l].passed++;
    worker_item *p = w->waiting[pick].first;
    w->waiting[pick].passed = 0;
    unlink_waiting(w, p);
    w->flying++;
    return p;
}

static void worker_run(void *context)
{
    worker_item *item = context;
    // Abandoning queued work should not delay current work or reload. Once a
    // calculation has started it retains its private captures until completion.
    if (!__atomic_load_n(&item->forgotten, __ATOMIC_ACQUIRE)) {
        if (item->measured) item->began_ns = purr_time_now_ns();
        const worker_item *previous = current_worker;
        current_worker = item;
        // A pool thread may next run another game or exit without calling
        // this library again. Never leave a new arena attached to it.
        const bool empty = !purr_scratch_slots && !previous;
        if (empty) {
            acquire(item->group);
            const purr_scratch_cache cache = item->group->scratch;
            item->group->scratch = (purr_scratch_cache){0};
            let_go(item->group);
            if (cache.memory) purr_scratch_borrow(cache);
        }
        item->work(item->context);
        if (empty) {
            purr_scratch_cache cache = purr_scratch_return();
            if (cache.memory) {
                acquire(item->group);
                if (!item->group->scratch.memory || item->group->scratch.slots < cache.slots) {
                    const purr_scratch_cache old = item->group->scratch;
                    item->group->scratch = cache;
                    cache = old;
                }
                let_go(item->group);
                free(cache.memory);
            }
        }
        current_worker = previous;
        if (item->measured) item->ended_ns = purr_time_now_ns();
    }
    if (!item->queued) return;
    // The provider's thread is free for the group's next. The item it gets stays alive until the provider says
    // it's done, and the group until then too (purr_workers_free waits for everything handed over).
    purr_workers *w = item->group;
    acquire(w);
    w->flying--;
    worker_item *next = hand_over(w);
    let_go(w);
    if (next) next->jobs->background(next->jobs->self, &next->job);
}

static void record(worker_item *p)
{
    if (p->recorded || !p->measured) return;
    p->recorded = true;
    // The host can toggle profiling while work is in flight. Never access the
    // profile from a background callback, or retain its storage across frames.
    purr_profile *profile = p->group->profile;
    if (!profile && p->jobs) profile = p->jobs->profile;
    if (!profile || !p->began_ns) return;
    purr_profile_count(&profile->workers, 4);
    purr_profile_add(&profile->workers, 0, "Queue wait", p->queued_ns, p->began_ns);
    purr_profile_add(&profile->workers, 1, "Compute", p->began_ns, p->ended_ns);
    profile->worker_runs++;
}

static uint32_t bucket(const uint32_t ticket, const uint32_t room)
{
    return (ticket * 2654435761u) & (room - 1u);
}

static worker_item *find(purr_workers *w, const uint32_t ticket)
{
    if (!w || !w->room || !ticket) return NULL;
    for (worker_item *p = w->buckets[bucket(ticket, w->room)]; p; p = p->hash_next)
        if (p->ticket == ticket) return p;
    return NULL;
}

static void grow(purr_workers *w)
{
    if (w->count < w->room) return;
    const uint32_t room = w->room ? w->room * 2u : 16u;
    if (room <= w->room || (uint64_t)room * sizeof *w->buckets > SIZE_MAX) purr_out_of_memory();
    worker_item **buckets = purr_alloc_zeroed(room, sizeof *buckets);
    for (worker_item *p = w->items; p; p = p->next) {
        const uint32_t at = bucket(p->ticket, room);
        p->hash_next = buckets[at];
        buckets[at] = p;
    }
    free(w->buckets);
    w->buckets = buckets;
    w->room = room;
}

static void dispose(purr_workers *w, worker_item *p)
{
    worker_item **at = &w->buckets[bucket(p->ticket, w->room)];
    while (*at != p) at = &(*at)->hash_next;
    *at = p->hash_next;
    if (p->previous) p->previous->next = p->next;
    else w->items = p->next;
    if (p->next) p->next->previous = p->previous;
    w->count--;
    w->capture_bytes -= p->capture_bytes;
    w->level_count[p->level]--;
    w->level_bytes[p->level] -= p->capture_bytes;
    purr_memory_sync();
    record(p);
    if (p->release) p->release(p->context);
    free(p);
}

static uint32_t reserve(purr_workers **workers, const purr_jobs *jobs, const uint32_t priority)
{
    if (!*workers) *workers = make_group();
    purr_workers *w = *workers;
    grow(w);
    worker_item *item = purr_alloc_zeroed(1, sizeof *item);
    // Never reuse a live ticket, including at the unsigned wrap boundary.
    do {
        if (++w->next == 0) ++w->next;
    } while (find(w, w->next));
    item->ticket = w->next;
    item->group = w;
    item->jobs = jobs;
    item->level = level_of(priority);
    item->job.work = worker_run;
    item->job.context = item;
    item->next = w->items;
    if (w->items) w->items->previous = item;
    w->items = item;
    const uint32_t at = bucket(item->ticket, w->room);
    item->hash_next = w->buckets[at];
    w->buckets[at] = item;
    w->count++;
    w->level_count[item->level]++;
    return item->ticket;
}

void purr_worker_submit(purr_workers *w, const uint32_t ticket, void (*work)(void *),
                        void (*release)(void *), void *context, const uint64_t capture_bytes)
{
    worker_item *item = find(w, ticket);
    if (!item || item->work || item->forgotten) {
        if (release) release(context);
        return;
    }
    item->work = work;
    item->release = release;
    item->context = context;
    item->capture_bytes = capture_bytes;
    w->capture_bytes += capture_bytes;
    w->level_bytes[item->level] += capture_bytes;
    const purr_jobs *jobs = item->jobs;
    item->measured = w->profile || (jobs && jobs->profile);
    if (item->measured) item->queued_ns = purr_time_now_ns();
    if (jobs && jobs->background) {
        item->submitted = item->queued = true;
        acquire(w);
        // A pool's threads but the caller's, which has its frame to make: nothing then waits in the provider's
        // own queue, where it would be in the order it came
        w->most = jobs->threads > 2u ? jobs->threads - 1u : 1u;
        worker_queue *q = &w->waiting[item->level];
        item->waiting = true;
        item->wait_previous = q->last;
        if (q->last) q->last->wait_next = item;
        else q->first = item;
        q->last = item;
        worker_item *next = hand_over(w);
        let_go(w);
        if (next) next->jobs->background(next->jobs->self, &next->job);
    }
}

uint32_t purr_worker_start(purr_workers **workers, const purr_jobs *jobs,
                           void (*work)(void *), void (*release)(void *), void *context)
{
    const uint32_t ticket = reserve(workers, jobs, PURR_WORKER_NORMAL);
    purr_worker_submit(*workers, ticket, work, release, context, 0);
    return ticket;
}

void purr_workers_frame(purr_workers **workers, const purr_worker_limits *limits, purr_profile *profile)
{
    if (!*workers) *workers = make_group();
    purr_workers *w = *workers;
    w->limits = limits ? *limits : (purr_worker_limits){0};
    if (!w->limits.pending) w->limits.pending = 64u;
    if (!w->limits.capture_bytes) w->limits.capture_bytes = UINT64_C(64) * 1024u * 1024u;
    if (!w->limits.transfer_bytes) w->limits.transfer_bytes = UINT64_C(4) * 1024u * 1024u;
    w->transferred = 0;
    w->profile = profile;
    purr_workers_collect(w);
}

bool purr_worker_transfer_ready(const purr_workers *w)
{
    return !w || !w->limits.transfer_bytes || w->transferred < w->limits.transfer_bytes;
}

uint64_t purr_worker_transfer_begin(const purr_workers *w)
{
    return w && w->profile ? purr_time_now_ns() : 0;
}

void purr_worker_transferred(purr_workers *w, const uint64_t bytes, const uint64_t began_ns, const bool result)
{
    if (w) w->transferred = bytes > UINT64_MAX - w->transferred ? UINT64_MAX : w->transferred + bytes;
    if (w && w->profile && began_ns) {
        purr_profile_count(&w->profile->workers, 4);
        purr_profile_add(&w->profile->workers, result ? 3u : 2u, result ? "Result transfer" : "Input capture",
                         began_ns, purr_time_now_ns());
    }
}

// Each priority has room of its own, so none keeps another out: the limits are what normal work may have
// pending and keep captured, urgent work has as much again, and background work half as much.
static uint64_t limit_at(const uint64_t limit, const uint8_t level)
{
    return level == 2u && limit > 1u ? limit / 2u : limit;
}

bool purr_worker_can_reserve_at(const purr_workers *w, const uint32_t priority)
{
    const uint8_t level = level_of(priority);
    if (w && ((!purr_worker_transfer_ready(w))
              || (w->limits.pending && w->level_count[level] >= limit_at(w->limits.pending, level))
              || (w->limits.capture_bytes && w->level_bytes[level] >= limit_at(w->limits.capture_bytes, level)))) return false;
    return true;
}

bool purr_worker_can_reserve(const purr_workers *w) { return purr_worker_can_reserve_at(w, PURR_WORKER_NORMAL); }

uint32_t purr_worker_reserve_at(purr_workers **workers, const purr_jobs *jobs, const uint32_t priority)
{
    if (!purr_worker_can_reserve_at(*workers, priority)) return 0;
    return reserve(workers, jobs, priority);
}

uint32_t purr_worker_reserve(purr_workers **workers, const purr_jobs *jobs)
{
    return purr_worker_reserve_at(workers, jobs, PURR_WORKER_NORMAL);
}

void *purr_worker_poll(purr_workers *w, const uint32_t ticket)
{
    worker_item *item = find(w, ticket);
    if (!item || item->forgotten || !item->work) return NULL;
    if (!item->submitted) {
        item->submitted = true;
        item->job.work(item->job.context);
        __atomic_store_n(&item->job.done, 1u, __ATOMIC_RELEASE);
    }
    if (!__atomic_load_n(&item->job.done, __ATOMIC_ACQUIRE)) return NULL;
    purr_memory_sync();
    record(item);
    return item->context;
}

bool purr_worker_known(const purr_workers *w, const uint32_t ticket)
{
    if (!w || !w->room || !ticket) return false;
    for (const worker_item *p = w->buckets[bucket(ticket, w->room)]; p; p = p->hash_next)
        if (p->ticket == ticket) return !p->forgotten;
    return false;
}

void purr_workers_collect(purr_workers *w)
{
    if (!w) return;
    worker_item **at = &w->retired;
    while (*at) {
        worker_item *p = *at;
        if (__atomic_load_n(&p->job.done, __ATOMIC_ACQUIRE)) {
            *at = p->retired_next;
            dispose(w, p);
        } else at = &p->retired_next;
    }
}

void purr_worker_forget(purr_workers *w, const uint32_t ticket)
{
    if (!ticket) return;
    worker_item *p = find(w, ticket);
    if (!p || p->forgotten) return;
    __atomic_store_n(&p->forgotten, 1u, __ATOMIC_RELEASE);
    // Work the provider was never handed goes at once, its captures with it
    bool waited = false;
    if (p->queued) {
        acquire(w);
        waited = p->waiting;
        if (waited) unlink_waiting(w, p);
        let_go(w);
    }
    if (waited || !p->submitted || __atomic_load_n(&p->job.done, __ATOMIC_ACQUIRE)) dispose(w, p);
    else {
        p->retired_next = w->retired;
        w->retired = p;
    }
}

void purr_worker_priority(purr_workers *w, const uint32_t ticket, const uint32_t priority)
{
    worker_item *p = find(w, ticket);
    if (!p || p->forgotten) return;
    const uint8_t level = level_of(priority);
    if (level == p->level) return;
    // One that waits for a thread goes to the end of its new level's queue, as one asked for now would. The
    // provider's threads read a waiting item's level, so it changes under the lock.
    worker_item *next = NULL;
    if (p->queued) acquire(w);
    const bool waited = p->queued && p->waiting;
    if (waited) unlink_waiting(w, p);
    w->level_count[p->level]--;
    w->level_bytes[p->level] -= p->capture_bytes;
    p->level = level;
    w->level_count[level]++;
    w->level_bytes[level] += p->capture_bytes;
    if (waited) {
        worker_queue *q = &w->waiting[level];
        p->waiting = true;
        p->wait_previous = q->last;
        if (q->last) q->last->wait_next = p;
        else q->first = p;
        q->last = p;
        next = hand_over(w);
    }
    if (p->queued) let_go(w);
    if (next) next->jobs->background(next->jobs->self, &next->job);
}

void purr_workers_free(purr_workers *w)
{
    if (!w) return;
    w->profile = NULL;
    // Nothing more is handed over: what waits in the group never runs, and `waiting` stays as it is from here
    acquire(w);
    w->closing = true;
    let_go(w);
    for (worker_item *p = w->items; p; p = p->next)
        __atomic_store_n(&p->forgotten, 1u, __ATOMIC_RELEASE);
    for (worker_item *p = w->items; p; p = p->next) {
        while (p->submitted && !p->waiting && !__atomic_load_n(&p->job.done, __ATOMIC_ACQUIRE)) {
            if (p->jobs && p->jobs->help) p->jobs->help(p->jobs->self, false);
            purr_yield();
        }
    }
    while (w->items) dispose(w, w->items);
    free(w->scratch.memory);
    free(w->buckets);
    free(w);
}

typedef struct parallel_work {
    void (*work)(void *, uint32_t);
    void *context;
    uint32_t count;
    uint64_t next;
    purr_heaps *match;
    purr_heaps *local;
    purr_store *stores;
    const worker_item *owner;
} parallel_work;

static void parallel_take(void *context)
{
    purr_memory_sync();
    parallel_work *p = context;
    const uint64_t mark = purr_scratch_mark();
    purr_heaps *match = purr_world_heaps[PURR_IN_MATCH], *local = purr_world_heaps[PURR_IN_LOCAL];
    purr_text_use(p->match, p->local);
    purr_store *const stores = purr_active_stores;
    purr_stores_use(p->stores);
    const worker_item *previous = current_worker;
    current_worker = p->owner;
    for (;;) {
        if (purr_worker_cancelled()) break;
        const uint64_t i = __atomic_fetch_add(&p->next, 1u, __ATOMIC_RELAXED);
        if (i >= p->count) break;
        p->work(p->context, (uint32_t)i);
    }
    current_worker = previous;
    purr_stores_use(stores);
    purr_text_use(match, local);
    if (!mark) purr_scratch_free();
    else purr_scratch_reset(mark);
}

bool purr_worker_parallel(const uint32_t count, void (*work)(void *, uint32_t), void *context, const uint64_t cost)
{
    const purr_jobs *jobs = worker_jobs;
    if (!jobs || !jobs->background || !jobs->help || jobs->threads < 2 || count < 2 || cost < 100000u) {
        if (!current_worker) return false;
        for (uint32_t i = 0; i < count && !purr_worker_cancelled(); i++) work(context, i);
        return true;
    }
    parallel_work p = {work, context, count, 0, purr_world_heaps[PURR_IN_MATCH], purr_world_heaps[PURR_IN_LOCAL], purr_active_stores, current_worker};
    purr_background tasks[31] = {{0}};
    uint32_t others = jobs->threads - 1u;
    if (others > 31u) others = 31u;
    if (others >= count) others = count - 1u;
    for (uint32_t i = 0; i < others; i++) {
        tasks[i].work = parallel_take;
        tasks[i].context = &p;
        tasks[i].helper = true;
        jobs->background(jobs->self, &tasks[i]);
    }
    parallel_take(&p);
    // The caller does all available iterations itself. A provider must be able
    // to run queued helpers while another background callback waits for them.
    for (uint32_t i = 0; i < others; i++) {
        while (!__atomic_load_n(&tasks[i].done, __ATOMIC_ACQUIRE)) {
            if (!jobs->help(jobs->self, true)) purr_yield();
        }
    }
    purr_memory_sync();
    return true;
}
