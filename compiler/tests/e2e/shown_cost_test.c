#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr_test.h"
#ifdef PURR_SHOWN_COST_THREADS
#include "purr/platform.h"
#include "purr/time.h"
#endif

// What a line shown once costs the simulation (shown_cost.purr): ten thousand entities that each pass one every
// tick. The world is the same world whether a machine hears the lines or not, and a machine that hears them hears
// each once with what it was handed. shown_cost_time measures a tick of each kind, from a release build.

#define COUNT 10000

static purr_views views;

PURR_TEST(shown_cost_the_lines_are_heard_or_not_and_the_world_is_the_same)
{
    static purr_world heard, unheard;
    static purr_local local;
    purr_event_log events = {0};
    purr_world_init(&heard, 1.0f / 60.0f);
    purr_world_init(&unheard, 1.0f / 60.0f);
    purr_local_init(&local);
    heard.Plan.lines = unheard.Plan.lines = COUNT;
    int last = 0;
    for (int tick = 0; tick < 6; tick++) {
        purr_world_tick_events(&heard, NULL, &events);
        purr_world_tick(&unheard);
        PURR_CHECK(purr_world_hash(&heard) == purr_world_hash(&unheard));
        purr_local_events(&local, &events);
        purr_frame(&heard, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        // Once the entities are there, each tick's ten thousand lines are heard that frame, each once
        if (last > 0) PURR_CHECK(local.Heard.rang - last == COUNT);
        last = local.Heard.rang;
    }
    PURR_CHECK(local.Heard.rang >= 4 * COUNT && local.Heard.rang % COUNT == 0 && local.Heard.levels > 0);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&heard);
    purr_world_free(&unheard);
}

#ifdef PURR_SHOWN_COST_THREADS
static void alone(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    work(context, 0);
}

// For measuring, from a release build with PURR_SHOWN_COST_TIME set: a tick's mean time over 300 ticks after 30, on
// one thread and on the pool, three rounds each, of
//   - ten thousand entities with no line (the same two writes),
//   - ten thousand that each pass a line nobody hears (purr_world_tick_on: a dedicated server, a machine that shows
//     nothing),
//   - ...and that a machine hears (purr_world_tick_events with a log), with the hearing timed apart: the log handed
//     on (purr_local_events) and the frame that runs a local handler for each (purr_frame).
PURR_TEST(shown_cost_time)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!getenv("PURR_SHOWN_COST_TIME") || !pool) return;
    static purr_world world;
    static purr_local local;
    static const char *const kinds[] = {"no line", "a line nobody hears", "a line a machine hears"};
    for (int round = 0; round < 3; round++) {
        for (int threads = 0; threads < 2; threads++) {
            for (int kind = 0; kind < 3; kind++) {
                const purr_jobs jobs = threads ? *pool : (purr_jobs){.threads = 1u, .run = alone};
                purr_event_log events = {0};
                purr_world_init(&world, 1.0f / 60.0f);
                purr_local_init(&local);
                if (kind == 0) world.Plan.quiet = COUNT;
                else world.Plan.lines = COUNT;
                uint64_t ticking = 0, handing = 0, hearing = 0;
                for (int i = 0; i < 330; i++) {
                    if (i == 30) ticking = handing = hearing = 0;
                    uint64_t began = purr_time_now_ns();
                    if (kind == 2) purr_world_tick_events(&world, &jobs, &events);
                    else purr_world_tick_on(&world, &jobs);
                    ticking += purr_time_now_ns() - began;
                    if (kind != 2) continue;
                    began = purr_time_now_ns();
                    purr_local_events(&local, &events);
                    handing += purr_time_now_ns() - began;
                    began = purr_time_now_ns();
                    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
                    hearing += purr_time_now_ns() - began;
                }
                printf("    %s, %s: %.1f microseconds a tick (%.1f nanoseconds an entity)", threads ? "the pool" : "one thread", kinds[kind], (double)ticking / 300.0 / 1e3,
                       (double)ticking / 300.0 / COUNT);
                if (kind == 2) {
                    printf(", and %.1f microseconds to hand the log on and %.1f for the frame that runs a local handler for each (%d heard)", (double)handing / 300.0 / 1e3,
                           (double)hearing / 300.0 / 1e3, local.Heard.rang);
                    PURR_CHECK(local.Heard.rang >= 328 * COUNT && local.Heard.rang % COUNT == 0);
                }
                printf("\n");
                purr_event_log_free(&events);
                purr_local_free(&local);
                purr_world_free(&world);
            }
        }
    }
}
#endif
