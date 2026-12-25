// Bodies going out and back every tick beside joints C's world is told of in the same ticks (off_threads.purr), ticked
// on one thread and on the tick's threads with every step shared out: each tick's hash is one thread's. TurnOff and
// SynchronizeJoints both change C's world and the stamp that tells its states apart, and so run one after the other.
// Native and web pin the same hashes.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "offthreads.h"
#include "purr_test.h"

#ifdef BOX3D_TEST_JOBS
#include "purr/jobs.h"
#include "purr/platform.h"
#endif

// bridge.c
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
bool b3t_body_in(int64_t id);
void b3t_share_from(int32_t bodies);
int32_t b3t_shared_steps(void);

// The match's hashes, tick by tick, hashed
#define OFF_THREADS_HASH UINT64_C(0xd456e4efc9378938)

enum { TICKS = 120 };

#define DT (1.0f / 60.0f)

// The boxes out of C's world, and how many of them of phase 1
static int out_of(const purr_world *w, int *of_phase_1)
{
    int out = 0;
    *of_phase_1 = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Blinking(w, e) || b3t_body_in(purr_get_Box3D_Body(w, e).id)) continue;
        out++;
        *of_phase_1 += purr_get_Blinking(w, e).phase == 1;
    }
    return out;
}

// The fastest wheel's turn about its joint's axis
static float fastest(const purr_world *w)
{
    float most = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Box3D_Body(w, e) || purr_has_Blinking(w, e)) continue;
        const float spin = purr_get_Box3D_Body(w, e).angularVelocity.z;
        if (spin > most) most = spin;
    }
    return most;
}

// On one thread, the tick's 120 hashes
static uint64_t play(purr_world *w)
{
    uint64_t sequence = 0;
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(w);
        const uint64_t hash = purr_world_hash(w);
        sequence = purr_hash_more(sequence, &hash, sizeof hash);
    }
    return sequence;
}

PURR_TEST(box3d_off_every_tick)
{
    static purr_world w;
    b3t_check(true, true);
    b3t_forget();
    purr_world_init(&w, DT);
    const uint64_t sequence = play(&w);
    int of_phase_1;
    const int out = out_of(&w, &of_phase_1);
    printf("    after %d ticks %d boxes are out (%d of phase 1); the fastest wheel turns at %g; the ticks hash to "
           "0x%016llx\n",
           TICKS, out, of_phase_1, (double)fastest(&w), (unsigned long long)sequence);
    // Phase 0's out in odd ticks, phase 1's in even ones, and the 120th is even
    PURR_CHECK(out == 4 && of_phase_1 == 4);
    PURR_CHECK(fastest(&w) > 1.0f);
    PURR_CHECK(sequence == OFF_THREADS_HASH);
    purr_world_free(&w);
}

#ifdef BOX3D_TEST_JOBS
PURR_TEST(box3d_off_beside_joints_on_threads)
{
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to compare\n");
        return;
    }
    static purr_world a, b;
    b3t_check(true, true);
    b3t_forget();
    purr_world_init(&a, DT);
    purr_world_init(&b, DT);
    b3t_share_from(2);
    const int32_t before = b3t_shared_steps();
    uint64_t sequence = 0;
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&a);
        purr_world_tick_on(&b, jobs);
        const uint64_t hash = purr_world_hash(&b);
        if (purr_world_hash(&a) != hash) printf("    tick %d came out different\n", i + 1);
        PURR_REQUIRE(purr_world_hash(&a) == hash);
        sequence = purr_hash_more(sequence, &hash, sizeof hash);
    }
    const int32_t shared = b3t_shared_steps() - before;
    printf("    %d of the %d steps on %u threads were shared out\n", shared, TICKS, (unsigned)jobs->threads);
    PURR_CHECK(shared == TICKS);
    PURR_CHECK(sequence == OFF_THREADS_HASH);
    b3t_share_from(0);
    purr_world_free(&a);
    purr_world_free(&b);
}
#endif
