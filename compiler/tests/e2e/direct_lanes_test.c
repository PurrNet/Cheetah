#include <stdlib.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"

#ifdef PURR_DIRECT_LANES_THREADS
#include "purr/platform.h"
#endif

enum { TICKS = 24, SNAP_AT = 8 };
#define DT (1.0f / 60.0f)

static void run_one(purr_world *w, purr_world *snaps, uint64_t hashes[TICKS], const purr_jobs *jobs)
{
    purr_world_init(w, DT);
    for (int t = 0; t < TICKS; t++) {
        if (snaps) purr_world_copy(&snaps[t], w);
        if (jobs) purr_world_tick_on(w, jobs);
        else purr_world_tick(w);
        hashes[t] = purr_world_hash(w);
    }
}

PURR_TEST(direct_lanes_match_across_snapshots_rollback_and_threads)
{
    purr_world plain = {0}, with_snaps = {0};
    purr_world *snaps = calloc(TICKS, sizeof *snaps);
    PURR_REQUIRE(snaps != NULL);
    uint64_t h_plain[TICKS], h_snaps[TICKS];

    run_one(&plain, NULL, h_plain, NULL);
    run_one(&with_snaps, snaps, h_snaps, NULL);

    for (int t = 0; t < TICKS; t++) {
        PURR_CHECK(h_plain[t] == h_snaps[t]);
    }
    // RefuseWorldWritesRead must have seen the pre-Set row copy on every tick after Seed (TICKS - 1 ticks).
    PURR_CHECK(plain.Config.worldReadCheck == TICKS - 1);
    PURR_CHECK(with_snaps.Config.worldReadCheck == TICKS - 1);
    // Writing Flags.first left the bools that share its lane as they were
    PURR_CHECK(plain.FlagState.flips > 0 && plain.FlagState.broken == 0);
    PURR_CHECK(with_snaps.FlagState.flips == plain.FlagState.flips && with_snaps.FlagState.broken == 0);
    // SoloStep ran 0 times on ticks 0..2, 1 time/tick on ticks 3..6 (4 runs), 2 times/tick on ticks 7..23 (34 runs).
    PURR_CHECK(plain.SoloState.runs == 38 && with_snaps.SoloState.runs == 38 && plain.SoloState.sum == with_snaps.SoloState.sum);
    // SoloOnceSpawn saw onceArmed=true on tick 7 with 2 Solo rows: row 0 flipped it false, row 1 stopped at its guard.
    PURR_CHECK(plain.SoloState.onceHits == 1 && with_snaps.SoloState.onceHits == 1);

    // Roll back to SNAP_AT and replay with snapshots held: must stay bit-identical.
    purr_world replay = {0};
    purr_world_copy(&replay, &snaps[SNAP_AT]);
    for (int t = SNAP_AT; t < TICKS; t++) {
        purr_world_tick(&replay);
        PURR_CHECK(purr_world_hash(&replay) == h_plain[t]);
    }
    purr_world_free(&replay);

#ifdef PURR_DIRECT_LANES_THREADS
    const purr_jobs *jobs = purr_platform_jobs();
    if (jobs) {
        purr_world threaded = {0};
        uint64_t h_threaded[TICKS];
        run_one(&threaded, NULL, h_threaded, jobs);
        for (int t = 0; t < TICKS; t++) {
            PURR_CHECK(h_threaded[t] == h_plain[t]);
        }
        purr_world_free(&threaded);
    }
#endif

    for (int t = 0; t < TICKS; t++) purr_world_free(&snaps[t]);
    free(snaps);
    purr_world_free(&with_snaps);
    purr_world_free(&plain);
}
