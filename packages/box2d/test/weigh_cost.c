// What the package's Weigh costs a tick where no body has a Weight (weigh_cost.purr): one line of JSON for each scene,
// a floor and as many boxes as the arguments say (0 and 1,000 without any), with
//
// - "tick": the ticks' nanoseconds, nearest-rank p50 and p10 of `samples` ticks after `warmup`, as purr_world_tick
//   runs them, on one thread, with no profile (which reads the clock around every system);
// - "weigh" and "systems": with a profile on the ticks' jobs (purr/profile.h), each system timed from its first task's
//   start to its last task's end, the mean nanoseconds of Box2D.Weigh and of every system together, with the clock's
//   own cost, "clock", the mean of two reads back to back, which each measurement holds once.
//
// A build without Weigh in the package (weigh_cost_without) says "weigh": null. weigh_cost.mjs runs the builds turn
// about and says what Weigh adds to a tick.

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/jobs.h"
#include "purr/profile.h"
#include "purr/time.h"
#include "weigh_cost.h"

enum { warmup = 120, samples = 2000 };

static int order_ns(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static uint32_t bodies_in(const purr_world *w)
{
    uint32_t count = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Box2D_Body(w, e) && purr_get_Box2D_Body(w, e).type == Box2D_BodyType_Dynamic) count++;
    }
    return count;
}

static double clock_ns(void)
{
    uint64_t sum = 0;
    for (int i = 0; i < 100000; i++) {
        const uint64_t a = purr_time_now_ns();
        const uint64_t b = purr_time_now_ns();
        sum += b - a;
    }
    return (double)sum / 100000.0;
}

static purr_world w;

static int measure(const uint32_t count, const double clock)
{
    static uint64_t times[samples];
    memset(&w, 0, sizeof w);
    purr_world_init(&w, 1.0f / 50.0f);
    w.Bench.bodies = (int32_t)count;
    purr_world_tick(&w);
    if (bodies_in(&w) != count) {
        fprintf(stderr, "weigh_cost: %u boxes, not %u\n", bodies_in(&w), count);
        return 1;
    }
    for (int i = 0; i < warmup; i++) purr_world_tick(&w);
    for (int i = 0; i < samples; i++) {
        const uint64_t t0 = purr_time_now_ns();
        purr_world_tick(&w);
        times[i] = purr_time_now_ns() - t0;
    }
    qsort(times, samples, sizeof *times, order_ns);
    const uint64_t p50 = times[(samples + 1) / 2 - 1], p10 = times[(samples + 9) / 10 - 1];
    // ...and each system, with a profile
    purr_profile profile = {0};
    const purr_jobs jobs = {.threads = 1, .profile = &profile};
    for (int i = 0; i < samples; i++) purr_world_tick_on(&w, &jobs);
    double weigh = -1, systems = 0;
    for (uint32_t s = 0; s < profile.systems.count; s++) {
        const purr_profile_time *t = &profile.systems.items[s];
        const double mean = t->measurements ? t->measured_ms * 1e6 / (double)t->measurements : 0;
        systems += mean;
        if (strcmp(t->name, "Box2D.Weigh") == 0) weigh = mean;
    }
    printf("{\"bodies\": %u, \"tick\": {\"p50\": %" PRIu64 ", \"p10\": %" PRIu64 "}, ", count, p50, p10);
    if (weigh < 0) printf("\"weigh\": null, ");
    else printf("\"weigh\": %.1f, ", weigh);
    printf("\"systems\": %.1f, \"system_count\": %u, \"clock\": %.1f}\n", systems, profile.systems.count, clock);
    purr_profile_free(&profile);
    purr_world_free(&w);
    return 0;
}

int main(int argc, char **argv)
{
    const double clock = clock_ns();
    if (argc < 2) return measure(0, clock) || measure(1000, clock);
    for (int i = 1; i < argc; i++) {
        if (measure((uint32_t)strtoul(argv[i], NULL, 10), clock)) return 1;
    }
    return 0;
}
