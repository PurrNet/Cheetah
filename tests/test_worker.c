#include "purr/worker.h"
#include "purr_test.h"

#include <stdlib.h>

#include "purr/page.h"
#include "purr/text.h"

typedef struct worker_probe {
    uint32_t ran;
    uint32_t released;
} worker_probe;

typedef struct deferred_workers {
    purr_background *first, *last;
} deferred_workers;

static void defer(void *self, purr_background *job)
{
    deferred_workers *queue = self;
    job->next = NULL;
    if (queue->last) queue->last->next = job;
    else queue->first = job;
    queue->last = job;
}

static void run(void *context) { ((worker_probe *)context)->ran++; }
static void release(void *context) { ((worker_probe *)context)->released++; }

static bool help(void *self, const bool helpers_only)
{
    deferred_workers *queue = self;
    if (!queue->first || helpers_only) return false;
    purr_background *job = queue->first;
    queue->first = job->next;
    if (!queue->first) queue->last = NULL;
    job->work(job->context);
    __atomic_store_n(&job->done, 1u, __ATOMIC_RELEASE);
    return true;
}

static void use_scratch(void *context)
{
    *(void **)context = purr_scratch_memory(2u * PURR_SCRATCH_BYTES);
}

PURR_TEST(worker_group_owns_reused_scratch)
{
    purr_scratch_free();
    deferred_workers queue = {0};
    const purr_jobs jobs = {.self = &queue, .threads = 2, .background = defer, .help = help};
    purr_workers *workers = NULL;
    void *first = NULL;
    for (int i = 0; i < 2; i++) {
        void *address = NULL;
        const uint32_t ticket = purr_worker_start(&workers, &jobs, use_scratch, NULL, &address);
        PURR_REQUIRE(ticket && help(&queue, false));
        PURR_CHECK(purr_worker_poll(workers, ticket) == &address);
        PURR_CHECK(address && !purr_scratch_slots && !purr_scratch_mark());
        if (i == 0) first = address;
        else PURR_CHECK(address == first);
        purr_worker_forget(workers, ticket);
    }
    purr_workers_free(workers);
}

PURR_TEST(worker_abandoned_queued_calculations_are_skipped)
{
    deferred_workers queue = {0};
    const purr_jobs jobs = {.self = &queue, .threads = 2, .background = defer, .help = help};
    purr_workers *workers = NULL;
    worker_probe cancelled = {0}, current = {0};
    const uint32_t old = purr_worker_start(&workers, &jobs, run, release, &cancelled);
    const uint32_t active = purr_worker_start(&workers, &jobs, run, release, &current);
    purr_worker_forget(workers, old);
    PURR_CHECK(cancelled.released == 0);
    PURR_CHECK(purr_worker_poll(workers, old) == NULL);
    while (help(&queue, false)) { }
    PURR_CHECK(cancelled.ran == 0);
    PURR_CHECK(purr_worker_poll(workers, active) == &current);
    PURR_CHECK(purr_worker_poll(workers, active) == &current);
    PURR_CHECK(current.ran == 1);
    purr_workers_collect(workers);
    PURR_CHECK(cancelled.released == 1);
    PURR_CHECK(current.released == 0);
    purr_worker_forget(workers, active);
    purr_worker_forget(workers, old);
    PURR_CHECK(current.released == 1 && cancelled.released == 1);
    purr_workers_free(workers);
}

PURR_TEST(worker_release_waits_for_provider_completion)
{
    deferred_workers queue = {0};
    const purr_jobs jobs = {.self = &queue, .threads = 2, .background = defer, .help = help};
    purr_workers *workers = NULL;
    worker_probe probe = {0};
    const uint32_t ticket = purr_worker_start(&workers, &jobs, run, release, &probe);
    purr_background *job = queue.first;
    queue.first = queue.last = NULL;
    job->work(job->context);
    PURR_CHECK(probe.ran == 1);
    // The callback has returned, but the provider still owns the queue item.
    purr_worker_forget(workers, ticket);
    purr_workers_collect(workers);
    PURR_CHECK(probe.released == 0);
    __atomic_store_n(&job->done, 1u, __ATOMIC_RELEASE);
    purr_workers_collect(workers);
    PURR_CHECK(probe.released == 1);
    purr_workers_free(workers);
}

PURR_TEST(worker_disposal_abandons_every_queued_calculation_before_helping)
{
    deferred_workers queue = {0};
    const purr_jobs jobs = {.self = &queue, .threads = 2, .background = defer, .help = help};
    purr_workers *workers = NULL;
    worker_probe probes[4] = {{0}};
    for (int i = 0; i < 4; i++) purr_worker_start(&workers, &jobs, run, release, &probes[i]);
    purr_workers_free(workers);
    PURR_CHECK(queue.first == NULL);
    for (int i = 0; i < 4; i++) PURR_CHECK(probes[i].ran == 0 && probes[i].released == 1);
    workers = NULL;
    for (int i = 0; i < 4; i++) purr_worker_start(&workers, NULL, run, release, &probes[i]);
    purr_workers_free(workers);
    for (int i = 0; i < 4; i++) PURR_CHECK(probes[i].ran == 0 && probes[i].released == 2);
}

PURR_TEST(worker_burst_lookup_and_retirement_keep_tickets_independent)
{
    enum { count = 16384 };
    worker_probe *probes = purr_alloc_zeroed(count, sizeof *probes);
    uint32_t *tickets = purr_alloc_zeroed(count, sizeof *tickets);
    deferred_workers queue = {0};
    const purr_jobs jobs = {.self = &queue, .threads = 2, .background = defer, .help = help};
    purr_workers *workers = NULL;
    for (uint32_t i = 0; i < count; i++)
        tickets[i] = purr_worker_start(&workers, &jobs, run, release, &probes[i]);
    // Retire half while the provider still owns their items, in a permutation
    // unrelated to insertion, list or bucket order. Repeated forget is harmless.
    for (uint32_t k = 0; k < count; k++) {
        const uint32_t i = (k * 4051u) & (count - 1u);
        if (i & 1u) continue;
        purr_worker_forget(workers, tickets[i]);
        purr_worker_forget(workers, tickets[i]);
    }
    while (help(&queue, false)) { }
    purr_workers_collect(workers);
    for (uint32_t k = 0; k < count; k++) {
        const uint32_t i = (k * 4051u) & (count - 1u);
        if (i & 1u) {
            PURR_CHECK(purr_worker_poll(workers, tickets[i]) == &probes[i]);
            PURR_CHECK(probes[i].ran == 1 && probes[i].released == 0);
        } else {
            PURR_CHECK(purr_worker_poll(workers, tickets[i]) == NULL);
            PURR_CHECK(probes[i].ran == 0 && probes[i].released == 1);
        }
        purr_worker_forget(workers, tickets[i]);
    }
    // Reuse the group after every bucket has been emptied. Stale tickets must
    // neither publish nor abandon any new item.
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t ticket = purr_worker_start(&workers, NULL, run, release, &probes[i]);
        purr_worker_forget(workers, tickets[i]);
        PURR_CHECK(purr_worker_poll(workers, ticket) == &probes[i]);
        purr_worker_forget(workers, ticket);
        PURR_CHECK(probes[i].released == 2);
    }
    purr_workers_free(workers);
    free(tickets);
    free(probes);
}

PURR_TEST(worker_admission_bounds_pending_captures_and_frame_transfers)
{
    purr_workers *workers = NULL;
    const purr_worker_limits limits = {.pending = 2, .capture_bytes = 24, .transfer_bytes = 16};
    purr_workers_frame(&workers, &limits, NULL);
    worker_probe probes[3] = {{0}};
    const uint32_t a = purr_worker_reserve(&workers, NULL);
    const uint32_t b = purr_worker_reserve(&workers, NULL);
    PURR_REQUIRE(a && b);
    PURR_CHECK(purr_worker_poll(workers, a) == NULL); // Not submitted yet
    PURR_CHECK(!purr_worker_reserve(&workers, NULL));
    purr_worker_transferred(workers, 8, 0, false);
    purr_worker_submit(workers, a, run, release, &probes[0], 8);
    purr_worker_transferred(workers, 8, 0, false);
    purr_worker_submit(workers, b, run, release, &probes[1], 8);
    PURR_CHECK(!purr_worker_transfer_ready(workers));
    PURR_CHECK(purr_worker_poll(workers, a) == &probes[0]);
    purr_worker_forget(workers, a);
    PURR_CHECK(!purr_worker_reserve(&workers, NULL)); // Frame budget is still spent
    purr_workers_frame(&workers, &limits, NULL);
    const uint32_t c = purr_worker_reserve(&workers, NULL);
    PURR_REQUIRE(c);
    purr_worker_transferred(workers, 32, 0, false);
    purr_worker_submit(workers, c, run, release, &probes[2], 32); // Oversize finishes; no permanent starvation
    PURR_CHECK(!purr_worker_transfer_ready(workers));
    purr_workers_frame(&workers, &limits, NULL);
    PURR_CHECK(purr_worker_transfer_ready(workers));
    purr_worker_forget(workers, b);
    PURR_CHECK(!purr_worker_reserve(&workers, NULL)); // Retained oversized capture
    PURR_CHECK(purr_worker_poll(workers, c) == &probes[2]);
    purr_worker_forget(workers, c);
    const uint32_t unused = purr_worker_reserve(&workers, NULL);
    PURR_REQUIRE(unused);
    purr_worker_forget(workers, unused); // Reservation has no callback/context
    purr_workers_free(workers);
    for (int i = 0; i < 3; i++) PURR_CHECK(probes[i].released == 1);
}

PURR_TEST(worker_profiles_publish_once_after_provider_completion)
{
    purr_profile profile = {0};
    deferred_workers queue = {0};
    const purr_jobs jobs = {.self = &queue, .threads = 2, .profile = &profile, .background = defer, .help = help};
    purr_workers *workers = NULL;
    worker_probe probe = {0};
    const uint32_t ticket = purr_worker_start(&workers, &jobs, run, release, &probe);
    PURR_CHECK(profile.workers.count == 0);
    PURR_REQUIRE(help(&queue, false));
    PURR_CHECK(profile.workers.count == 0); // Background code never mutates the profile
    PURR_CHECK(purr_worker_poll(workers, ticket) == &probe);
    PURR_REQUIRE(profile.workers.count == 4);
    PURR_CHECK(profile.worker_runs == 1 && profile.workers.items[0].measurements == 1);
    PURR_CHECK(profile.workers.items[1].measurements == 1);
    PURR_CHECK(purr_worker_poll(workers, ticket) == &probe);
    purr_worker_forget(workers, ticket);
    PURR_CHECK(profile.worker_runs == 1);
    purr_profile_clear(&profile);
    PURR_CHECK(profile.worker_runs == 0 && profile.workers.items[1].total == 0.0);
    PURR_CHECK(profile.workers.items[1].measurements == 1);
    purr_workers_free(workers);
    purr_profile_free(&profile);
}

// Calculations that say which they are, in the order a provider's one thread ran them.
typedef struct ordered_probe {
    uint32_t *order, *runs;
    uint32_t id, released;
} ordered_probe;

static void run_ordered(void *context)
{
    ordered_probe *p = context;
    p->order[(*p->runs)++] = p->id;
}
static void release_ordered(void *context) { ((ordered_probe *)context)->released++; }

static uint32_t start_at(purr_workers **workers, const purr_jobs *jobs, const uint32_t priority, ordered_probe *probe)
{
    const uint32_t ticket = purr_worker_reserve_at(workers, jobs, priority);
    if (ticket) purr_worker_submit(*workers, ticket, run_ordered, release_ordered, probe, 0);
    return ticket;
}

PURR_TEST(worker_priorities_order_queued_calculations_and_keep_each_levels_order)
{
    deferred_workers queue = {0};
    const purr_jobs jobs = {.self = &queue, .threads = 2, .background = defer, .help = help};
    purr_workers *workers = NULL;
    uint32_t order[8] = {0}, runs = 0;
    ordered_probe probes[7];
    static const uint32_t priorities[7] = {PURR_WORKER_BACKGROUND, PURR_WORKER_BACKGROUND, PURR_WORKER_NORMAL, PURR_WORKER_URGENT,
                                           77u, PURR_WORKER_URGENT, PURR_WORKER_BACKGROUND}; // An unknown number is normal
    for (uint32_t i = 0; i < 7; i++) {
        probes[i] = (ordered_probe){order, &runs, i, 0};
        PURR_REQUIRE(start_at(&workers, &jobs, priorities[i], &probes[i]));
    }
    // The provider has the first alone, whatever its priority: it's never taken back or passed
    PURR_CHECK(queue.first && !queue.first->next);
    while (help(&queue, false)) { }
    static const uint32_t want[7] = {0, 3, 5, 2, 4, 1, 6};
    PURR_REQUIRE(runs == 7);
    for (uint32_t i = 0; i < 7; i++) PURR_CHECK(order[i] == want[i]);
    purr_workers_free(workers);
    for (uint32_t i = 0; i < 7; i++) PURR_CHECK(probes[i].released == 1);
}

PURR_TEST(worker_priorities_hand_a_provider_as_many_as_its_other_threads)
{
    deferred_workers queue = {0};
    const purr_jobs jobs = {.self = &queue, .threads = 4, .background = defer, .help = help};
    purr_workers *workers = NULL;
    uint32_t order[8] = {0}, runs = 0;
    ordered_probe probes[6];
    for (uint32_t i = 0; i < 6; i++) {
        probes[i] = (ordered_probe){order, &runs, i, 0};
        start_at(&workers, &jobs, i == 5 ? PURR_WORKER_URGENT : PURR_WORKER_BACKGROUND, &probes[i]);
    }
    uint32_t handed = 0;
    for (const purr_background *job = queue.first; job; job = job->next) handed++;
    PURR_CHECK(handed == 3);
    while (help(&queue, false)) { }
    // The three it had, then the urgent one before the background ones that waited with it
    static const uint32_t want[6] = {0, 1, 2, 5, 3, 4};
    PURR_REQUIRE(runs == 6);
    for (uint32_t i = 0; i < 6; i++) PURR_CHECK(order[i] == want[i]);
    purr_workers_free(workers);
}

PURR_TEST(worker_priorities_age_so_nothing_waits_for_ever)
{
    enum { urgent = 64 };
    deferred_workers queue = {0};
    const purr_jobs jobs = {.self = &queue, .threads = 2, .background = defer, .help = help};
    purr_workers *workers = NULL;
    const purr_worker_limits limits = {.pending = 1024};
    purr_workers_frame(&workers, &limits, NULL);
    uint32_t order[urgent + 8] = {0}, runs = 0;
    ordered_probe probes[urgent + 4];
    static const uint32_t first[4] = {PURR_WORKER_NORMAL, PURR_WORKER_BACKGROUND, PURR_WORKER_NORMAL, PURR_WORKER_NORMAL};
    for (uint32_t i = 0; i < 4; i++) { // The provider's, then one background and two normal ones that wait
        probes[i] = (ordered_probe){order, &runs, 1000 + i, 0};
        PURR_REQUIRE(start_at(&workers, &jobs, first[i], &probes[i]));
    }
    for (uint32_t i = 0; i < urgent; i++) {
        probes[4 + i] = (ordered_probe){order, &runs, i, 0};
        PURR_REQUIRE(start_at(&workers, &jobs, PURR_WORKER_URGENT, &probes[4 + i]));
    }
    while (help(&queue, false)) { }
    PURR_REQUIRE(runs == urgent + 4);
    // With urgent work always waiting, a normal one starts after every four urgent starts, and the background
    // one after sixteen starts of the others
    static const uint32_t want[19] = {1000, 0, 1, 2, 3, 1002, 4, 5, 6, 7, 1003, 8, 9, 10, 11, 12, 13, 1001, 14};
    for (uint32_t i = 0; i < 19; i++) PURR_CHECK(order[i] == want[i]);
    for (uint32_t i = 19; i < urgent + 4; i++) PURR_CHECK(order[i] == i - 4);
    purr_workers_free(workers);
}

PURR_TEST(worker_priorities_release_cancelled_waiting_work_at_once)
{
    deferred_workers queue = {0};
    const purr_jobs jobs = {.self = &queue, .threads = 2, .background = defer, .help = help};
    purr_workers *workers = NULL;
    uint32_t order[4] = {0}, runs = 0;
    ordered_probe probes[4];
    uint32_t tickets[4];
    for (uint32_t i = 0; i < 4; i++) {
        probes[i] = (ordered_probe){order, &runs, i, 0};
        tickets[i] = start_at(&workers, &jobs, i == 2 ? PURR_WORKER_URGENT : PURR_WORKER_NORMAL, &probes[i]);
    }
    purr_worker_forget(workers, tickets[2]); // Waiting, the next to start: gone with its captures, never run
    PURR_CHECK(probes[2].released == 1);
    purr_worker_forget(workers, tickets[0]); // The provider's: skipped there, released once it says it's done
    PURR_CHECK(probes[0].released == 0);
    purr_worker_forget(workers, tickets[2]);
    while (help(&queue, false)) { }
    purr_workers_collect(workers);
    PURR_CHECK(runs == 2 && order[0] == 1 && order[1] == 3);
    PURR_CHECK(probes[0].released == 1 && probes[2].released == 1);
    PURR_CHECK(purr_worker_poll(workers, tickets[1]) == &probes[1] && purr_worker_poll(workers, tickets[2]) == NULL);
    purr_workers_free(workers);
    for (uint32_t i = 0; i < 4; i++) PURR_CHECK(probes[i].released == 1);
}

PURR_TEST(worker_priority_changed_moves_waiting_work_to_its_new_queue)
{
    deferred_workers queue = {0};
    const purr_jobs jobs = {.self = &queue, .threads = 2, .background = defer, .help = help};
    purr_workers *workers = NULL;
    const purr_worker_limits limits = {.pending = 4};
    purr_workers_frame(&workers, &limits, NULL);
    uint32_t order[8] = {0}, runs = 0;
    ordered_probe probes[5];
    uint32_t tickets[5];
    for (uint32_t i = 0; i < 5; i++) { // The provider's, then two background and two normal ones that wait
        probes[i] = (ordered_probe){order, &runs, i, 0};
        tickets[i] = start_at(&workers, &jobs, i == 1 || i == 2 ? PURR_WORKER_BACKGROUND : PURR_WORKER_NORMAL, &probes[i]);
        PURR_REQUIRE(tickets[i]);
    }
    PURR_CHECK(!purr_worker_can_reserve_at(workers, PURR_WORKER_BACKGROUND)); // Half the limit: two
    purr_worker_priority(workers, tickets[2], PURR_WORKER_URGENT); // The later background one, before all that wait
    purr_worker_priority(workers, tickets[3], PURR_WORKER_BACKGROUND); // A normal one, after the background one left
    purr_worker_priority(workers, tickets[0], PURR_WORKER_URGENT); // The provider's: it keeps its place
    purr_worker_priority(workers, tickets[4], PURR_WORKER_NORMAL); // What it had already
    purr_worker_priority(workers, 9999u, PURR_WORKER_URGENT); // No such ticket
    // Each is counted where it is now: background has two again, urgent two of its four
    PURR_CHECK(!purr_worker_can_reserve_at(workers, PURR_WORKER_BACKGROUND));
    PURR_CHECK(purr_worker_can_reserve_at(workers, PURR_WORKER_URGENT) && purr_worker_can_reserve(workers));
    PURR_CHECK(queue.first && !queue.first->next);
    while (help(&queue, false)) { }
    static const uint32_t want[5] = {0, 2, 4, 1, 3};
    PURR_REQUIRE(runs == 5);
    for (uint32_t i = 0; i < 5; i++) PURR_CHECK(order[i] == want[i]);
    // One that was forgotten has no priority to change
    purr_worker_forget(workers, tickets[1]);
    purr_worker_priority(workers, tickets[1], PURR_WORKER_URGENT);
    purr_workers_free(workers);
    for (uint32_t i = 0; i < 5; i++) PURR_CHECK(probes[i].released == 1);
}

PURR_TEST(worker_priorities_admit_each_level_by_its_own_room)
{
    purr_workers *workers = NULL;
    const purr_worker_limits limits = {.pending = 8, .capture_bytes = 80};
    purr_workers_frame(&workers, &limits, NULL);
    uint32_t tickets[24], count = 0;
    while (count < 24 && (tickets[count] = purr_worker_reserve_at(&workers, NULL, PURR_WORKER_BACKGROUND)) != 0) count++;
    PURR_CHECK(count == 4 && !purr_worker_can_reserve_at(workers, PURR_WORKER_BACKGROUND)); // Half the limit
    PURR_CHECK(purr_worker_can_reserve(workers) && purr_worker_can_reserve_at(workers, PURR_WORKER_NORMAL));
    while (count < 24 && (tickets[count] = purr_worker_reserve(&workers, NULL)) != 0) count++;
    PURR_CHECK(count == 12 && !purr_worker_can_reserve(workers)); // The limit, whatever else is pending
    while (count < 24 && (tickets[count] = purr_worker_reserve_at(&workers, NULL, PURR_WORKER_URGENT)) != 0) count++;
    PURR_CHECK(count == 20 && !purr_worker_can_reserve_at(workers, PURR_WORKER_URGENT));
    purr_worker_forget(workers, tickets[0]); // Room of a level is that level's alone
    PURR_CHECK(purr_worker_can_reserve_at(workers, PURR_WORKER_BACKGROUND) && !purr_worker_can_reserve(workers));
    for (uint32_t i = 1; i < count; i++) purr_worker_forget(workers, tickets[i]);
    // Captures kept, likewise: background work to half of them
    worker_probe probe = {0};
    const uint32_t back = purr_worker_reserve_at(&workers, NULL, PURR_WORKER_BACKGROUND);
    purr_worker_submit(workers, back, run, release, &probe, 40);
    PURR_CHECK(!purr_worker_can_reserve_at(workers, PURR_WORKER_BACKGROUND) && purr_worker_can_reserve(workers));
    const uint32_t normal = purr_worker_reserve(&workers, NULL);
    purr_worker_submit(workers, normal, run, release, &probe, 80);
    PURR_CHECK(!purr_worker_can_reserve(workers) && purr_worker_can_reserve_at(workers, PURR_WORKER_URGENT));
    const uint32_t urgent = purr_worker_reserve_at(&workers, NULL, PURR_WORKER_URGENT);
    purr_worker_submit(workers, urgent, run, release, &probe, 80);
    PURR_CHECK(!purr_worker_can_reserve_at(workers, PURR_WORKER_URGENT));
    purr_worker_forget(workers, normal);
    PURR_CHECK(purr_worker_can_reserve(workers) && !purr_worker_can_reserve_at(workers, PURR_WORKER_URGENT));
    purr_workers_free(workers);
    PURR_CHECK(probe.released == 3);
}
