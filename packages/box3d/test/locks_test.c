// What a body's locks cost, and what they don't change (locks.purr)

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "locks.h"
#include "purr/jobs.h"
#include "purr/profile.h"
#include "purr/time.h"
#include "purr_test.h"

#ifdef BOX3D_TEST_JOBS
#include "purr/platform.h"
#endif

#define DT (1.0f / 60.0f)

void b3t_forget(void);
int32_t b3t_looked(void); // Runs of rows the package's systems went through (kept.inc)
int64_t b3t_settings_rows(void); // BodySettings rows ConfigureBodies went through (controls.inc)
void b3t_check(bool on, bool whenever); // Every committed page is compared with Box3D's arena
void b3t_keep(bool on);   // Off: every run is gone through, as if nothing had been kept

static purr_world w;
static purr_world kept;

static void start(const int balls, const bool settings, const bool locked)
{
    b3t_forget();
    purr_world_init(&w, DT);
    w.Drop.balls = balls;
    w.Drop.settings = settings;
    w.Drop.locked = locked;
}

// The match after some ticks, code changing its settings or not, on every platform and in every configuration
#define FALLEN_HASH UINT64_C(0x517352c5ba551c37)
#define HANDLED_HASH UINT64_C(0x0b7e2d57325a4f41)

// Settings left alone, or found as Box3D has them, leave the match as going through every one does: tick by tick, and
// in a match set back every few ticks and played again, as a client's rollbacks do.
PURR_TEST(box3d_locks_left_alone_change_nothing)
{
    enum { BALLS = 300, TICKS = 240 };
    for (int handled = 0; handled < 2; handled++) {
        static uint64_t hashes[TICKS];
        for (int way = 0; way < 3; way++) { // Everything gone through; as a match has it; ...set back and played again
            b3t_keep(way != 0);
            start(BALLS, true, true);
            w.Drop.handled = handled;
            for (int i = 0; i < TICKS; i++) {
                if (way == 2 && i % 5 == 0) purr_world_copy(&kept, &w);
                purr_world_tick(&w);
                const uint64_t hash = purr_world_hash(&w);
                if (way == 0) hashes[i] = hash;
                if (hash != hashes[i]) printf("    way %d: tick %d came out otherwise\n", way, i);
                PURR_REQUIRE(hash == hashes[i]);
                if (way == 2 && i % 5 == 4 && i % 10 == 9) {
                    purr_world_copy(&w, &kept);
                    for (int k = i - 4; k <= i; k++) {
                        purr_world_tick(&w);
                        PURR_REQUIRE(purr_world_hash(&w) == hashes[k]);
                    }
                }
            }
            purr_world_free(&w);
            purr_world_free(&kept);
        }
        b3t_keep(true);
        const uint64_t want = handled ? HANDLED_HASH : FALLEN_HASH;
        if (hashes[TICKS - 1] != want) printf("    the hash is 0x%016llx\n", (unsigned long long)hashes[TICKS - 1]);
        PURR_CHECK(hashes[TICKS - 1] == want);
    }
}

// More awake than one run of the digest's holds (B3_DIGEST_RUN), and hundreds of pages to keep each tick
#define CROWD_HASH UINT64_C(0x5538805267c4fc31)

// A crowd's state is digested and kept on the tick's threads: a match on one thread, on the pool's, and one set back and
// played again on them are the same, and what was kept is what Box3D holds, byte for byte.
PURR_TEST(box3d_locks_crowd_kept_on_threads)
{
    enum { BALLS = 1300, TICKS = 90 };
    static uint64_t hashes[TICKS];
    purr_jobs jobs = {.threads = 1};
    b3t_check(true, false);
    for (int way = 0; way < 3; way++) { // One thread; the pool's; ...set back and played again
#ifdef BOX3D_TEST_JOBS
        if (way && purr_platform_jobs()) jobs = *purr_platform_jobs();
#endif
        start(BALLS, false, false);
        for (int i = 0; i < TICKS; i++) {
            if (way == 2 && i % 6 == 0) purr_world_copy(&kept, &w);
            purr_world_tick_on(&w, &jobs);
            const uint64_t hash = purr_world_hash(&w);
            if (way == 0) hashes[i] = hash;
            if (hash != hashes[i]) printf("    way %d: tick %d came out otherwise\n", way, i);
            PURR_REQUIRE(hash == hashes[i]);
            if (way == 2 && i % 6 == 5) {
                purr_world_copy(&w, &kept);
                for (int k = i - 5; k <= i; k++) {
                    purr_world_tick_on(&w, &jobs);
                    PURR_REQUIRE(purr_world_hash(&w) == hashes[k]);
                }
            }
        }
        purr_world_free(&w);
        purr_world_free(&kept);
    }
    b3t_check(false, false);
    if (hashes[TICKS - 1] != CROWD_HASH) printf("    the hash is 0x%016llx\n", (unsigned long long)hashes[TICKS - 1]);
    PURR_CHECK(hashes[TICKS - 1] == CROWD_HASH);
}

// Balls at rest whose turning is locked cost what any body at rest does: no system goes through a run of them. A time
// can't say so on a busy machine, and a count can.
PURR_TEST(box3d_locks_at_rest_are_left_alone)
{
    start(200, true, true);
    for (int i = 0; i < 900; i++) {
        purr_world_tick(&w);
        (void)purr_world_hash(&w);
    }
    const int32_t looked = b3t_looked();
    const int64_t read = b3t_settings_rows();
    PURR_CHECK(read > 0);
    for (int i = 0; i < 20; i++) {
        purr_world_tick(&w);
        purr_world_copy(&kept, &w);
        (void)purr_world_hash(&w);
    }
    PURR_CHECK(b3t_looked() == looked && b3t_settings_rows() == read);
    purr_world_free(&w);
    purr_world_free(&kept);
}

// How many ticks the costs below are measured over: few, which says they run, unless LOCKS_COST=1 asks for times to go by
static int measured_ticks(void)
{
    return getenv("LOCKS_COST") ? 120 : 6;
}

static void costs(const char *what, const bool settings, const bool locked)
{
    enum { BALLS = 2304, SPANS = 3 };
    const int ticks = measured_ticks();
    static purr_profile profile;
    const purr_jobs alone = {.threads = 1, .profile = &profile};
    start(BALLS, settings, locked);
    for (int span = 0; span < SPANS; span++) {
        purr_profile_clear(&profile);
        uint64_t took = 0, after = 0;
        for (int i = 0; i < ticks; i++) {
            const uint64_t began = purr_time_now_ns();
            purr_world_tick_on(&w, &alone);
            const uint64_t ticked = purr_time_now_ns();
            purr_world_copy(&kept, &w); // As a match keeps and hashes each tick
            (void)purr_world_hash(&w);
            took += ticked - began;
            after += purr_time_now_ns() - ticked;
        }
        int awake = 0;
        for (uint32_t i = 0; i < w.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&w.entities, i);
            if (purr_has_Ball(&w, e)) awake += !purr_get_Box3D_Body(&w, e).asleep;
        }
        printf("    %-26s ticks %3d to %3d: %.3f ms a tick, keeping and hashing it %.3f; %d balls awake\n", what, span * ticks,
               (span + 1) * ticks, (double)took / (ticks * 1e6), (double)after / (ticks * 1e6), awake);
        for (uint32_t i = 0; getenv("LOCKS_SYSTEMS") && i < profile.systems.count; i++) {
            const double ms = profile.systems.items[i].total / ticks;
            if (ms >= 0.005) printf("        %-28s %.4f ms\n", profile.systems.items[i].name, ms);
        }
    }
    purr_world_free(&w);
    purr_world_free(&kept);
}

// A client that predicts wrongly every tick, as one whose guess of another player's input goes otherwise: three ticks
// a tick, the middle of them from an older world (the server's tick again, then the guess), with balls coming all the time
static void rolled_back(const char *what, const bool settings, const bool locked, const bool threads)
{
    enum { BALLS = 2000 };
    const int ticks = measured_ticks();
    static purr_profile profile;
    static purr_world sure, guess, old;
    purr_jobs jobs = {.threads = 1};
#ifdef BOX3D_TEST_JOBS
    if (threads && purr_platform_jobs()) jobs = *purr_platform_jobs();
#else
    if (threads) return;
#endif
    jobs.profile = &profile;
    b3t_forget();
    purr_world_init(&sure, DT);
    sure.Drop.balls = BALLS;
    sure.Drop.settings = settings;
    sure.Drop.locked = locked;
    for (int i = 0; i < 2 * ticks; i++) purr_world_tick(&sure);
    purr_profile_clear(&profile);
    for (int i = 0; i < ticks; i++) {
        purr_world_copy(&old, &sure);
        sure.Drop.balls = BALLS + i + 1;
        purr_world_tick_on(&sure, &jobs);
        (void)purr_world_hash(&sure);
        purr_world_copy(&guess, &sure);
        for (int k = 0; k < 2; k++) {
            purr_world_tick_on(&guess, &jobs);
            purr_world_copy(&kept, &guess);
        }
    }
    double all = 0;
    for (uint32_t i = 0; i < profile.systems.count; i++) all += profile.systems.items[i].total;
    printf("    rolled back, %-26s %.3f ms a tick\n", what, all / (3 * ticks));
    for (uint32_t i = 0; getenv("LOCKS_SYSTEMS") && i < profile.systems.count; i++) {
        const double ms = profile.systems.items[i].total / (3 * ticks);
        if (ms >= 0.005) printf("        %-28s %.4f ms\n", profile.systems.items[i].name, ms);
    }
    purr_world_free(&sure);
    purr_world_free(&guess);
    purr_world_free(&old);
    purr_world_free(&kept);
}

PURR_TEST(box3d_locks_rolled_back)
{
    rolled_back("no BodySettings:", false, false, false);
    rolled_back("turn locked:", true, true, false);
    rolled_back("threads, no BodySettings:", false, false, true);
    rolled_back("threads, turn locked:", true, true, true);
}

PURR_TEST(box3d_locks_cost)
{
    costs("no BodySettings:", false, false);
    costs("BodySettings, free:", true, false);
    costs("BodySettings, turn locked:", true, true);
}
