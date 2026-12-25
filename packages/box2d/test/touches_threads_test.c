// What touches each of 1,200 crates, asked by every crate before the step (touches_threads.purr, Physics.Touches): on one
// thread with the match's hash pinned, and on the tick's threads, where the crates' questions are shared out and each
// takes the bridge's turn to find the world it asks of (bridge.c, b2t_seek and find_begin): each tick's hash is one
// thread's, and the first question of a tick has the world made from the match's image.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "touchesthreads.h"
#include "purr_test.h"

#ifdef BOX2D_TEST_JOBS
#include "purr/jobs.h"
#include "purr/platform.h"
#endif

// Built with the thread sanitizer, which has nothing to say of one thread: the one-thread pin is left to the other
// builds
#if defined(__SANITIZE_THREAD__)
#define UNDER_TSAN 1
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define UNDER_TSAN 1
#endif
#endif
#ifndef UNDER_TSAN
#define UNDER_TSAN 0
#endif

// bridge.c
void b2t_forget(void);
void b2t_check(bool on, bool whenever);
int32_t b2t_restores(void);
void b2t_share_from(int32_t bodies);
int32_t b2t_asking_threads(void);

#define DT (1.0f / 60.0f)

// The match after its 30 ticks on one thread
#define TOUCHES_THREADS_HASH UINT64_C(0x2a66aabb213acc57)

static purr_world a;
static purr_world b;

typedef struct told {
    int askers, touching, on_floor, in_sensor, differ;
} told;

// What the crates were told in the last tick: how many touch something, how many the floor, how many are in the
// sensor, and how many were told a different count of their body than of themselves
static told what_told(const purr_world *w)
{
    told t = {0};
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Asker(w, e)) continue;
        const Asker asker = purr_get_Asker(w, e);
        t.askers++;
        t.touching += asker.touching > 0;
        t.on_floor += asker.floor;
        t.in_sensor += asker.sensors > 0;
        t.differ += asker.touching != asker.own;
    }
    return t;
}

static void start(purr_world *w)
{
    b2t_forget();
    b2t_check(true, true);
    purr_world_init(w, DT);
    // Nothing falls asleep: a world at rest isn't stepped, and its ticks aren't shared out
    w->Box2D_Physics.sleeping = false;
}

PURR_TEST(box2d_touches_of_a_crowd)
{
    if (UNDER_TSAN) {
        printf("    on one thread: left to the builds without the thread sanitizer\n");
        return;
    }
    enum { TICKS = 30 };
    start(&a);
    for (int i = 0; i < TICKS; i++) purr_world_tick(&a);
    const told t = what_told(&a);
    printf("    after %d ticks, of %d crates %d touch something, %d the floor and %d are in the sensor; the hash is "
           "0x%016llx\n",
           TICKS, t.askers, t.touching, t.on_floor, t.in_sensor, (unsigned long long)purr_world_hash(&a));
    PURR_CHECK(t.askers == 1200 && t.touching == t.askers && t.differ == 0);
    PURR_CHECK(t.on_floor >= 100 && t.in_sensor >= 48);
    PURR_CHECK(purr_world_hash(&a) == TOUCHES_THREADS_HASH);
    purr_world_free(&a);
}

#ifdef BOX2D_TEST_JOBS
PURR_TEST(box2d_touches_on_every_thread)
{
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to compare\n");
        return;
    }
    enum { TICKS = 30 }; // By then every crate rests on another or the floor: the tsan build's 10 left 800 in the air
    start(&a);
    purr_world_init(&b, DT);
    b.Box2D_Physics.sleeping = false;
    b2t_share_from(64); // So that the steps are shared out, and with them the tick's systems, on every platform
    // Both on this thread first, until there's an image to ask of: this thread has asked from here on, so the threads
    // counted after it are other ones
    for (int i = 0; i < 3; i++) {
        purr_world_tick(&a);
        purr_world_tick(&b);
    }
    const int32_t asked_before = b2t_asking_threads();
    const int32_t restored_before = b2t_restores();
    // C's world forgotten before every tick, so that the tick's first question has it made while the others wait their
    // turn; as many ticks as it takes for another thread to have asked, which is the threads' to say
    int ticks = 0;
    for (; ticks < 20000 && (ticks < TICKS || b2t_asking_threads() == asked_before); ticks++) {
        b2t_forget();
        purr_world_tick(&a);
        b2t_forget();
        purr_world_tick_on(&b, jobs);
        if (purr_world_hash(&a) != purr_world_hash(&b)) printf("    tick %d came out different\n", ticks);
        PURR_REQUIRE(purr_world_hash(&a) == purr_world_hash(&b));
    }
    const told t = what_told(&b);
    printf("    %d crates asked what touches them for %d ticks, on %d threads beside this one (of %u in all), with "
           "Box2D's world made from the image %d times to answer; %d touch something, %d the floor, %d are in the "
           "sensor, %d were told of their body other than of themselves\n",
           t.askers, ticks, (int)(b2t_asking_threads() - asked_before), (unsigned)jobs->threads,
           (int)(b2t_restores() - restored_before), t.touching, t.on_floor, t.in_sensor, t.differ);
    PURR_CHECK(t.askers == 1200 && t.touching == t.askers && t.differ == 0);
    PURR_CHECK(b2t_asking_threads() > asked_before);
    PURR_CHECK(b2t_restores() - restored_before == 2 * ticks); // Each match, each tick: once, whichever thread asked first
    b2t_share_from(0);
    purr_world_free(&a);
    purr_world_free(&b);
}
#endif
