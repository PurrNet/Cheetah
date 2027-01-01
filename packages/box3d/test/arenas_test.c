#include <stdio.h>

#include "arenas.h"
#include "purr/resident.h"
#include "purr_test.h"
#ifdef BOX3D_TEST_JOBS
#include "purr/platform.h"
#endif

// Box3D's state in several arenas (purr/resident.h, Several arenas of a kind). Taken to another one before every tick, with
// the memory it was in given back, a match goes as it does where it stays, and so does one that ticks run again of.

void b3t_check(bool on, bool whenever);
void b3t_forget(void);
int32_t b3t_restores(void);
int32_t b3t_turns(void);

enum { TICKS = 420 };

static purr_world a, back;
static uint64_t went[TICKS];

static void start(const uint32_t most, const bool turns)
{
    purr_resident_arenas_test(most, turns);
    b3t_forget();
    b3t_check(true, true);
    purr_world_free(&a);
    purr_world_init(&a, 1.0f / 60.0f);
}

// Whether the match goes as it did with one arena, running some of its ticks again on the way
static bool goes_the_same(const purr_jobs *jobs, const int again)
{
    for (int i = 0; i < TICKS; i++) {
        if (again && i % 20 == 0) purr_world_copy(&back, &a);
        purr_world_tick_on(&a, jobs);
        if (purr_world_hash(&a) != went[i]) {
            printf("    tick %d came out different\n", i);
            return false;
        }
        if (!again || i % 20 != again) continue;
        purr_world_copy(&a, &back);
        i -= again + 1;
        for (int k = 0; k <= again; k++) {
            purr_world_tick_on(&a, jobs);
            if (purr_world_hash(&a) != went[++i]) return false;
        }
    }
    return true;
}

PURR_TEST(box3d_a_state_goes_to_other_arenas)
{
    start(1, false);
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&a);
        went[i] = purr_world_hash(&a);
    }
    PURR_CHECK(a.Script.made > 150);
#ifdef BOX3D_TEST_JOBS
    const purr_jobs *jobs = purr_platform_jobs();
#else
    const purr_jobs *jobs = NULL;
#endif
    for (int threads = 0; threads < (jobs ? 2 : 1); threads++) {
        const purr_jobs *on = threads ? jobs : NULL;
        start(1, false);
        PURR_CHECK(goes_the_same(on, 7));
        start(0, true);
        const int32_t restores = b3t_restores();
        PURR_CHECK(goes_the_same(on, 0));
        PURR_CHECK(b3t_restores() - restores >= TICKS - 1);
        start(0, true);
        PURR_CHECK(goes_the_same(on, 7));
    }
    purr_resident_arenas_test(0, false);
    purr_world_free(&a);
    purr_world_free(&back);
}

// Two states a client goes between, each where its last tick left it
PURR_TEST(box3d_finds_each_state_where_it_was_left)
{
    static purr_world ahead;
    start(0, false);
    for (int i = 0; i < 200; i++) purr_world_tick(&a);
    purr_world_copy(&ahead, &a);
    for (int i = 200; i < 207; i++) purr_world_tick(&ahead);
    int32_t restores = 0, turns = 0;
    for (int i = 200; i < 260; i++) {
        if (i == 220) {
            restores = b3t_restores();
            turns = b3t_turns();
        }
        purr_world_tick(&a);
        PURR_CHECK(purr_world_hash(&a) == went[i]);
        purr_world_tick(&ahead);
        PURR_CHECK(purr_world_hash(&ahead) == went[i + 7]);
    }
    PURR_CHECK(b3t_restores() == restores);
    PURR_CHECK(b3t_turns() - turns == 80);
    size_t bytes;
    PURR_CHECK(purr_resident_arenas(a.Box3D_Physics.state.kind, &bytes) == 2);
    purr_world_free(&a);
    purr_world_free(&ahead);
}
