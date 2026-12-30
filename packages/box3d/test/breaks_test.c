// Joints measured over the step and broken (breaks.purr): Measured's force is the mean of the step's substeps, as
// PhysX measures a joint, where Joint.force stays the last substep's; a joint breaks where that passes its limit,
// after the joint has settled, and both its bodies hear JointBroke while the joint is there, the step it broke in holding
// and the next not; NaN, infinity, a joint to its own body and a joint whose body is destroyed are safe; a joint
// asleep isn't measured until it's woken; a joint whose body is off is out with it and comes back as it was; a match
// set back to a snapshot before a break breaks again at the same tick with the same force, with what the package kept
// and without, and with C's world made again every tick; the steps shared out on threads hash as one thread's. Native
// and web pin the same hashes.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "breaks.h"
#include "purr_test.h"

#ifdef BOX3D_TEST_JOBS
#include "purr/jobs.h"
#include "purr/platform.h"
#endif

// bridge.c
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
void b3t_keep(bool on);
void b3t_share_from(int32_t bodies);
int32_t b3t_shared_steps(void);

enum { TICKS = 50, KINDS = 24 };

// The 50 ticks' hashes, one after another
#define BREAKS_HASH UINT64_C(0x2958ed06afff436d)

static void start_at(purr_world *w, float dt)
{
    b3t_check(true, true);
    b3t_forget();
    b3t_keep(true);
    purr_world_init(w, dt);
}

static void start(purr_world *w)
{
    start_at(w, 1.0f / 50.0f);
}

static purr_entity at(purr_list list, int index)
{
    return *(const purr_entity *)purr_list_at(list, index, sizeof(purr_entity));
}

static float length(purr_float3 v)
{
    return sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
}

static bool near(const float a, const float b, const float within)
{
    return a > b - within && a < b + within;
}

static Rig rig(purr_world *w, int kind)
{
    return purr_get_Rig(w, at(w->Rigs.boxes, kind));
}

static bool holds(purr_world *w, int kind)
{
    return purr_has_Box3D_Joint(w, at(w->Rigs.joints, kind));
}

// The tick each kind's joint broke in (0: it held), as Unity's probe has it where the two agree, and the force each
// was handed
static const int broke_at[KINDS] = {6, 6, 0, 0, 6, 6, 0, 0, 12, 12, 0, 0, 6, 13, 16, 0, 6, 45, 0, 0, 0, 0, 0, 0};

// Push sets the same downward speed before step 12 at either rate. Rig 11's 100 N weld lets us
// read the whole step even when rig 10's otherwise identical 65 N weld has gone.
PURR_TEST(box3d_breaks_tick_rate)
{
    for (int hz = 50; hz <= 60; hz += 10) {
        purr_world w = {0};
        start_at(&w, 1.0f / (float)hz);
        for (int i = 0; i < 11; i++) purr_world_tick(&w);
        const purr_entity weld = at(w.Rigs.joints, 11);
        const float rest = length(purr_get_Box3D_Measured(&w, weld).force);
        PURR_CHECK(holds(&w, 10));
        purr_world_tick(&w);
        const float hit = length(purr_get_Box3D_Measured(&w, weld).force);
        const Rig limited = rig(&w, 10);
        printf("    %d Hz: rest %.4f N, hit %.4f N, 65 N weld broke at tick %d (0 means held)\n",
               hz, (double)rest, (double)hit, limited.brokeAt);
        PURR_CHECK(near(rest, 9.81f, 0.001f));
        PURR_CHECK(near(hit, 9.81f + (float)hz, 0.001f));
        PURR_CHECK(holds(&w, 10) == (hz == 50));
        PURR_CHECK(limited.brokeAt == (hz == 50 ? 0 : 12));
        if (hz == 60) PURR_CHECK(near(limited.force, hit, 0.001f));
        purr_world_free(&w);
    }
}

PURR_TEST(box3d_breaks_as_unity)
{
    purr_world w = {0};
    start(&w);
    float vy_at_break[KINDS] = {0}, vy_after[KINDS] = {0};
    while (w.Rigs.tick < TICKS) {
        purr_world_tick(&w);
        const int t = w.Rigs.tick;
        for (int k = 0; k < KINDS; k++) {
            const purr_entity box = at(w.Rigs.boxes, k);
            if (!purr_has_Box3D_Body(&w, box)) continue;
            const Box3D_Body body = purr_get_Box3D_Body(&w, box);
            if (broke_at[k] && t == broke_at[k]) vy_at_break[k] = body.velocity.y;
            if (broke_at[k] && t == broke_at[k] + 1) vy_after[k] = body.velocity.y;
        }
        if (t == 12) {
            // The hit: what the step gave over its substeps, Unity's 59.81, where the last substep held 9.81
            const purr_entity j = at(w.Rigs.joints, 10);
            const float measured = length(purr_get_Box3D_Measured(&w, j).force), last = length(purr_get_Box3D_Joint(&w, j).force);
            printf("    the hit: measured %.4f, the last substep %.4f\n", (double)measured, (double)last);
            PURR_CHECK(near(measured, 59.81f, 1e-3f));
            PURR_CHECK(near(last, 9.81f, 1e-4f));
        }
        if (t == 20) {
            // A hinge a meter aside, settled: Unity's currentTorque of 9.81, and its force the weight
            const Box3D_Measured hinge = purr_get_Box3D_Measured(&w, at(w.Rigs.joints, 6));
            printf("    the hinge: force %.4f, torque %.4f\n", (double)length(hinge.force), (double)length(hinge.torque));
            PURR_CHECK(near(length(hinge.torque), 9.81f, 0.01f));
            PURR_CHECK(near(length(hinge.force), 9.81f, 0.01f));
            // Measured with no limits: what code reads as currentForce, never broken
            PURR_CHECK(near(length(purr_get_Box3D_Measured(&w, at(w.Rigs.joints, 18)).force), 9.81f, 1e-4f));
        }
        // Bodies that go off (Off: from tick 21 to 22, the tick after each is added and taken away). Box3D takes the
        // joint out with either body and brings it back as it was; Unity's probe differs,
        // and these pin what the package does
        const Box3D_Body fell = purr_get_Box3D_Body(&w, at(w.Rigs.boxes, 22)), lifted = purr_get_Box3D_Body(&w, at(w.Rigs.boxes, 23));
        if (t == 22) {
            // Rig 22's other body out: nothing holds its box, which has fallen two steps
            PURR_CHECK(near(fell.velocity.y, -0.3924f, 1e-3f) && fell.position.y < 129.995f);
            // Rig 23's box out where it was, though its other body was put 5 meters up
            PURR_CHECK(near(lifted.position.y, 140, 1e-3f));
        }
        if (t == 23) {
            // Back: the weld catches rig 22's box, the step measuring the fall stopped and the weight, 29.43, not
            // past its 1000
            PURR_CHECK(near(fell.velocity.y, 0, 1e-3f));
            PURR_CHECK(near(length(purr_get_Box3D_Measured(&w, at(w.Rigs.joints, 22)).force), 29.43f, 0.01f));
        }
        if (t == 30) {
            // ...where it was
            PURR_CHECK(near(fell.position.y, 130, 1e-3f));
        }
        if (t == 38) {
            // Rig 23's box drawn up to its other body's new place by the weld's own correction, which is no force: nothing
            // measured past its weight
            PURR_CHECK(near(lifted.position.y, 145, 1e-3f));
            PURR_CHECK(near(length(purr_get_Box3D_Measured(&w, at(w.Rigs.joints, 23)).force), 9.81f, 0.01f));
        }
        if (t == 39) {
            // Asleep since before it was measured: not measured, not broken
            const Box3D_Measured asleep = purr_get_Box3D_Measured(&w, at(w.Rigs.joints, 17));
            PURR_CHECK(asleep.steps == 0 && length(asleep.force) == 0);
        }
    }
    for (int k = 0; k < KINDS; k++) {
        if (k == 20) {
            // Its box destroyed at tick 3: the joint went with it, and nothing was sent
            PURR_CHECK(!purr_has_Box3D_Body(&w, at(w.Rigs.boxes, k)) && !holds(&w, k));
            continue;
        }
        const Rig r = rig(&w, k);
        printf("    kind %2d: heard %d at %d, force %.4f, joint there %d, falling %g then %g\n", k, r.heard, r.brokeAt,
               (double)r.force, r.jointThere, (double)vy_at_break[k], (double)vy_after[k]);
        if (k == 19) {
            // To its own body: refused, never in the world, and nothing broke
            PURR_CHECK(r.heard == 0 && !holds(&w, k));
            continue;
        }
        if (!broke_at[k]) {
            PURR_CHECK(r.heard == 0 && holds(&w, k));
            continue;
        }
        PURR_CHECK(r.heard == 1 && r.brokeAt == broke_at[k]);
        // Its other body is told the same of itself: what it held the box up by drew it down. Not of the box's own joint
        const Top top = purr_get_Top(&w, at(w.Rigs.tops, k));
        PURR_CHECK(top.heard == (k == 1 ? 0 : 1));
        if (k != 1) {
            PURR_CHECK(near(length(top.force), r.force, 1e-4f) && top.force.y < 0);
            PURR_CHECK(purr_entity_equal(top.other, at(w.Rigs.boxes, k)));
        }
        PURR_CHECK(r.jointThere && !holds(&w, k));
        // The step it broke in held; the next held nothing
        PURR_CHECK(near(vy_at_break[k], 0, 1e-3f) || k == 12 || k == 13);
        PURR_CHECK(vy_after[k] < vy_at_break[k] - 0.19f);
    }
    // What each was handed: its force's length as it broke, whichever limit it passed
    PURR_CHECK(near(rig(&w, 0).force, 9.81f, 1e-4f) && near(rig(&w, 1).force, 9.81f, 1e-4f) && near(rig(&w, 16).force, 9.81f, 1e-4f));
    PURR_CHECK(near(rig(&w, 4).force, 9.81f, 0.05f) && near(rig(&w, 5).force, 9.81f, 0.05f));
    PURR_CHECK(near(rig(&w, 8).force, 59.81f, 1e-3f) && near(rig(&w, 9).force, 59.81f, 1e-3f));
    PURR_CHECK(near(rig(&w, 14).force, 9.81f, 1e-4f) && near(rig(&w, 17).force, 9.81f, 1e-4f));
    // ...its torque about the anchor: a weld's at its box's top, none; a hinge's a meter aside, the weight's 9.81
    PURR_CHECK(near(rig(&w, 0).torque, 0, 1e-3f) && near(rig(&w, 8).torque, 0, 1e-3f));
    PURR_CHECK(near(rig(&w, 4).torque, 9.81f, 0.1f) && near(rig(&w, 5).torque, 9.81f, 0.1f));
    // ...and the body it joined the box to: the static body over a weld's box, and a meter aside of a hinge's
    for (int k = 0; k < KINDS; k++) {
        if (!broke_at[k] || k == 12 || k == 13) continue;
        const purr_entity other = rig(&w, k).other;
        PURR_CHECK(purr_has_Box3D_Body(&w, other));
        if (!purr_has_Box3D_Body(&w, other)) continue;
        const Box3D_Body body = purr_get_Box3D_Body(&w, other);
        const bool hinge = k >= 4 && k < 8;
        PURR_CHECK(body.type == Box3D_BodyType_Static);
        PURR_CHECK(near(body.position.x, (float)(k * 3) - (hinge ? 1.0f : 0.0f), 1e-4f));
    }
    purr_world_free(&w);
}

// The same ticks from a snapshot taken the tick before a break: the same hashes tick by tick, so the same joints break
// at the same ticks with the same forces, with what the package kept and without, and with C's world made again from
// the match's state before every tick. From tick 5's (four break at 6) and tick 11's (the hit breaks two at 12)
PURR_TEST(box3d_breaks_snapshot_replay)
{
    enum { FIRST = 5, SECOND = 11 };
    static uint64_t went[TICKS + 1];
    purr_world w = {0}, saved[2] = {{0}};
    start(&w);
    uint64_t sequence = 0;
    while (w.Rigs.tick < TICKS) {
        purr_world_tick(&w);
        const int t = w.Rigs.tick;
        went[t] = purr_world_hash(&w);
        sequence = purr_hash_more(sequence, &went[t], sizeof went[t]);
        if (t == FIRST) purr_world_copy(&saved[0], &w);
        if (t == SECOND) purr_world_copy(&saved[1], &w);
    }
    printf("    the %d ticks hash to %016llx\n", TICKS, (unsigned long long)sequence);
    PURR_CHECK(sequence == BREAKS_HASH);
    const Rig hit = rig(&w, 8);
    for (int round = 0; round < 6; round++) {
        const int from = round & 1, way = round >> 1; // way 0: kept; 1: nothing kept; 2: C's world made every tick
        b3t_keep(way != 1);
        purr_world b = {0};
        purr_world_copy(&b, &saved[from]);
        while (b.Rigs.tick < TICKS) {
            if (way == 2) b3t_forget();
            purr_world_tick(&b);
            if (purr_world_hash(&b) != went[b.Rigs.tick]) printf("    round %d: tick %d came out different\n", round, b.Rigs.tick);
            PURR_REQUIRE(purr_world_hash(&b) == went[b.Rigs.tick]);
        }
        const Rig again = rig(&b, 8);
        PURR_CHECK(again.brokeAt == hit.brokeAt && again.force == hit.force);
        purr_world_free(&b);
    }
    b3t_keep(true);
    purr_world_free(&saved[0]);
    purr_world_free(&saved[1]);
    purr_world_free(&w);
}

#ifdef BOX3D_TEST_JOBS
// The same ticks with the steps shared out on the tick's threads, where one body awake is enough to share one: each
// tick's hash is one thread's, and the 50 hash to BREAKS_HASH
PURR_TEST(box3d_breaks_on_threads)
{
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to compare\n");
        return;
    }
    purr_world a = {0}, b = {0};
    start(&a);
    purr_world_init(&b, 1.0f / 50.0f);
    b3t_share_from(1);
    int shared = 0;
    uint64_t sequence = 0;
    while (b.Rigs.tick < TICKS) {
        purr_world_tick(&a);
        const int32_t before = b3t_shared_steps();
        purr_world_tick_on(&b, jobs);
        shared += b3t_shared_steps() > before;
        const uint64_t hash = purr_world_hash(&b);
        if (purr_world_hash(&a) != hash) printf("    tick %d came out different\n", b.Rigs.tick);
        PURR_REQUIRE(purr_world_hash(&a) == hash);
        sequence = purr_hash_more(sequence, &hash, sizeof hash);
    }
    printf("    %d of the %d steps on %u threads were shared out\n", shared, TICKS, (unsigned)jobs->threads);
    PURR_CHECK(shared > 0);
    PURR_CHECK(sequence == BREAKS_HASH);
    b3t_share_from(0);
    purr_world_free(&a);
    purr_world_free(&b);
}
#endif
