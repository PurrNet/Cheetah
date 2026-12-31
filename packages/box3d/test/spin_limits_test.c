// How fast a body spins where its engine's project, or the body itself, says how fast it may (spin_limits.purr): what it's told as
// a step starts, as in Unity (6000.0.85f2, whose numbers these are), Unreal and Godot, and what it touches can add to that until the
// next. Told of no limit it's Box3D's own, an eighth of a turn a step, and told of a higher one no more than a quarter.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "spin_limits.h"
#include "purr_test.h"

// bridge.c
void b3t_forget(void);
void b3t_check(bool on, bool whenever);

enum { RATE = 50, SPUN = 9 };
#define EIGHTH (0.25f * 3.14159265f * RATE)

static const float own[SPUN] = {-1, 0, 3, 50, 100, 1000, NAN, -1, 7};

static purr_entity the(const purr_world *w, bool (*has)(const purr_world *, purr_entity), int skip)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (has(w, e) && skip-- == 0) return e;
    }
    PURR_CHECK(false);
    return (purr_entity){0};
}

static bool rolling(const purr_world *w, const purr_entity e) { return purr_has_Rolling(w, e); }
static bool driven(const purr_world *w, const purr_entity e) { return purr_has_Driven(w, e); }
static bool fallen(const purr_world *w, const purr_entity e) { return purr_has_Fallen(w, e); }

static float turned(const purr_quaternion from, const purr_quaternion to)
{
    const purr_float4 a = from.value, b = to.value;
    return 2 * acosf(fminf(1, fabsf(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w)));
}

static bool spins_right(const purr_world *w, const float limit)
{
    bool right = true;
    int seen = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Spun(w, e)) continue;
        seen++;
        const Spun spun = purr_get_Spun(w, e);
        const Box3D_Body body = purr_get_Box3D_Body(w, e);
        const float its = own[spun.ordinal] >= 0 ? own[spun.ordinal] : limit, told = spun.ordinal == 7 ? 30 : spun.ordinal == 8 ? 5 : 400;
        const float most = its > EIGHTH ? fminf(its, 2 * EIGHTH) : its >= 0 ? its : EIGHTH;
        // A kinematic body goes as it's told, whatever its limit
        const float want = body.type == Box3D_BodyType_Kinematic ? told : fminf(told, most);
        const float spin = body.angularVelocity.y, by = turned(spun.facing, body.rotation) * RATE;
        // Each of its four substeps turns it by twice the arc whose tangent is half of what it would go: 1% less of a quarter
        const float turns = 8 * atanf(want / (8 * RATE)) * RATE;
        if (fabsf(spin - want) < 0.001f * want + 0.0001f && fabsf(by - turns) < 0.001f * turns + 0.02f) continue;
        printf("    limit %g, body %d: it spins at %g and turned by %g a second, not %g and %g\n", (double)limit, spun.ordinal, (double)spin, (double)by, (double)want,
               (double)turns);
        right = false;
    }
    return right && seen == SPUN;
}

PURR_TEST(box3d_a_body_spins_no_faster_than_it_may)
{
    static purr_world w;
    static const float limits[] = {-1, 7, 0, 50, 1000, NAN};
    for (size_t i = 0; i < sizeof limits / sizeof *limits; i++) {
        purr_world_init(&w, 1.0f / RATE);
        w.Box3D_Physics.maxAngularVelocity = limits[i];
        for (int tick = 0; tick < 5; tick++) {
            purr_world_tick(&w);
            PURR_CHECK(spins_right(&w, limits[i]));
        }
        purr_world_free(&w);
    }
}

// The ground turns a ball that slides on it by 1.177 radians a second in each step, and Unity's, which may spin at 7, is at 8.177 as
// each ends. The limit is what it starts the next step with. (Box3D's ground is there from the second step on)
PURR_TEST(box3d_the_ground_turns_a_ball_past_its_limit)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / RATE);
    w.Box3D_Physics.maxAngularVelocity = 7;
    static const struct { int tick; float speed, spin; } unity[] = {{4, 19.529f, 4.709f}, {10, 18.823f, 8.177f}, {20, 17.646f, 8.177f}};
    size_t at = 0;
    for (int tick = 1; tick <= 20; tick++) {
        purr_world_tick(&w);
        if (at == sizeof unity / sizeof *unity || tick != unity[at].tick) continue;
        const Box3D_Body ball = purr_get_Box3D_Body(&w, the(&w, rolling, 0));
        const float late = tick < 7 ? 1.177f : 0.02f; // A step's friction, while it still spins up
        const bool right = fabsf(ball.velocity.x - unity[at].speed) < 0.12f && fabsf(-ball.angularVelocity.z - unity[at].spin) < late;
        if (!right) printf("    tick %d: %g m/s and %g radians a second, and Unity's %g and %g\n", tick, (double)ball.velocity.x, (double)-ball.angularVelocity.z,
                           (double)unity[at].speed, (double)unity[at].spin);
        PURR_CHECK(right);
        at++;
    }
    PURR_CHECK(at == sizeof unity / sizeof *unity);
    purr_world_free(&w);
}

enum { TICKS = 40, KEPT = 15 };

// A limit that code writes as the match goes is the match's: it holds from the step it's written before, and again after a rollback,
// whatever C's world was doing meanwhile
PURR_TEST(box3d_a_limit_written_as_it_plays_is_rolled_back)
{
    static purr_world w, kept, other;
    static uint64_t went[TICKS + 1];
    b3t_forget();
    b3t_check(true, true);
    purr_world_init(&w, 1.0f / RATE);
    w.Box3D_Physics.maxAngularVelocity = 9;
    float spin = 0;
    for (int tick = 0; tick < TICKS; tick++) {
        purr_world_tick(&w);
        const float may = tick < 10 ? 12 : tick < 20 ? 30 : tick < 30 ? 4 : 9;
        spin = fminf(spin + 5, may);
        const float got = purr_get_Box3D_Body(&w, the(&w, driven, 0)).angularVelocity.y;
        if (fabsf(got - spin) > 0.001f) printf("    tick %d: %g, not %g\n", tick, (double)got, (double)spin);
        PURR_CHECK(fabsf(got - spin) <= 0.001f);
        went[tick] = purr_world_hash(&w);
        if (tick == KEPT) purr_world_copy(&kept, &w);
    }
    for (int run = 0; run < 3; run++) {
        purr_world_copy(&w, &kept);
        purr_world_copy(&other, &kept);
        other.Box3D_Physics.maxAngularVelocity = 2;
        for (int tick = KEPT + 1; tick < TICKS; tick++) {
            if (run == 1) b3t_forget();
            // Another match from the same state, whose limit is another
            if (run == 2) purr_world_tick(&other);
            purr_world_tick(&w);
            PURR_CHECK(purr_world_hash(&w) == went[tick]);
        }
        if (run == 2) PURR_CHECK(fabsf(purr_get_Box3D_Body(&other, the(&other, driven, 0)).angularVelocity.y - 2) < 0.001f);
    }
    purr_world_free(&w);
    purr_world_free(&kept);
    purr_world_free(&other);
}

// One that never spins that fast is where it would have been, to the bit
PURR_TEST(box3d_a_limit_a_body_never_reaches_changes_nothing)
{
    static purr_world none, high;
    purr_world_init(&none, 1.0f / RATE);
    purr_world_init(&high, 1.0f / RATE);
    high.Box3D_Physics.maxAngularVelocity = 35;
    float fastest = 0;
    for (int tick = 0; tick < 200; tick++) {
        purr_world_tick(&none);
        purr_world_tick(&high);
        for (int i = 0; i < 30; i++) {
            const Box3D_Body a = purr_get_Box3D_Body(&none, the(&none, fallen, i)), b = purr_get_Box3D_Body(&high, the(&high, fallen, i));
            PURR_CHECK(memcmp(&a.position, &b.position, sizeof a.position) == 0 && memcmp(&a.rotation, &b.rotation, sizeof a.rotation) == 0
                       && memcmp(&a.velocity, &b.velocity, sizeof a.velocity) == 0 && memcmp(&a.angularVelocity, &b.angularVelocity, sizeof a.angularVelocity) == 0);
            fastest = fmaxf(fastest, sqrtf(a.angularVelocity.x * a.angularVelocity.x + a.angularVelocity.y * a.angularVelocity.y + a.angularVelocity.z * a.angularVelocity.z));
        }
    }
    printf("    the fastest spun at %g\n", (double)fastest);
    PURR_CHECK(fastest > 1 && fastest < 35);
    purr_world_free(&none);
    purr_world_free(&high);
}
