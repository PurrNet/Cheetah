// The package's PurrRigidbody2D in a game written in C# (compiler/csharp/tests/identity-rigidbody2d, whose lowered Purr this
// is), run with the Box2D package: `GetComponent<PurrRigidbody2D>()` is the entity's Box2D.Body. Every number below is
// worked out by hand from the C#'s comments: a body of 2 kilograms (a box a meter wide, 2 kilograms a square meter,
// whose inertia is 2 * (1 + 1) / 12 = 1/3 about its center), 50 ticks a second, no gravity until the code asks.
// Unity's angles are degrees, the Body's radians.
//
// A class's tick k reads what the step of tick k - 1 made of what it wrote then: its method that changes the
// PurrRigidbody2D runs before the package's step (the lowering's [Before(Box2D.PhysicsStages.Step)]), so what it writes
// is in its own tick's step. Were it after, every push would show a tick later. Each class's Watch says it runs after
// the step, and reads what its own tick's step made.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

bool b2t_body_in(int64_t id); // The package's bridge: whether Box2D has a body in its world

#define FIND(type)                                                                     \
    static bool find_##type(type *out, purr_entity *at)                                \
    {                                                                                  \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {                    \
            const purr_entity e = purr_entity_in_slot(&world.entities, i);             \
            if (!purr_has_##type(&world, e)) continue;                                 \
            *out = purr_get_##type(&world, e);                                         \
            if (at) *at = e;                                                           \
            return true;                                                               \
        }                                                                              \
        return false;                                                                  \
    }
FIND(Kicker)
FIND(Spinner)
FIND(Switches)

// Whether `v` is (x, y) to within what a step's float arithmetic leaves, saying what it is where it isn't
static bool near2(const char *what, const int tick, const purr_float2 v, const float x, const float y)
{
    const float e = 1e-4f;
    if (fabsf(v.x - x) <= e && fabsf(v.y - y) <= e) return true;
    printf("    %s at its tick %d is (%.7g, %.7g), not (%g, %g)\n", what, tick, v.x, v.y, x, y);
    return false;
}

// ...and a number of degrees, to within what Box2D's turn over its substeps leaves (it turns by the tangent of each
// substep's angle, not the angle: under a hundredth of a degree here)
static bool near_degrees(const char *what, const int tick, const float v, const float degrees)
{
    if (fabsf(v - degrees) <= 0.01f) return true;
    printf("    %s at its tick %d is %.7g, not %g\n", what, tick, v, degrees);
    return false;
}

static const float radian = 57.2957795f; // Degrees

// Ticks until each class has run once: the scene's entities are made in the first tick, and their bodies in the
// step after
static void begin(void)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Kicker k = {0};
    for (int i = 0; i < 4 && !(find_Kicker(&k, NULL) && k.ticks == 1); i++) purr_world_tick(&world);
}

// Each ForceMode2D: an impulse divided by the mass, along a vector and along x; a force over the tick that is, along a
// vector and along y; then the velocity set whole and its x alone. `after` is read after the step, by a method that
// says so ([After(PhysicsStages.Step)]): this tick's step, where `before` is the last one's.
PURR_TEST(identity_rigidbody2d_run_each_force_mode)
{
    begin();
    Kicker k = {0};
    PURR_REQUIRE(find_Kicker(&k, NULL) && k.ticks == 1);
    static const float before[][2] = {{0, 0}, {0, 1}, {1.5f, 1}, {2, 1}, {2, 0.75f}, {0, 0.5f}, {1, 0.5f}};
    for (int t = 1; t <= 7; t++) {
        if (t > 1) purr_world_tick(&world);
        PURR_REQUIRE(find_Kicker(&k, NULL) && k.ticks == t);
        PURR_CHECK(near2("Kicker.before", t, k.before, before[t - 1][0], before[t - 1][1]));
        const int next = t < 7 ? t : 6;
        PURR_CHECK(near2("Kicker.after", t, k.after, before[next][0], before[next][1]));
    }
    purr_world_free(&world);
}

// A body set to a quarter turn has its own x along the world's y: a push along its own x is the world's y, a point a
// meter along it is a meter up, and a meter up the world is a meter along its own x. A torque's impulse turns it by
// its inertia's third, in radians, which Unity reads in degrees; a turning speed set in degrees is the Body's radians;
// a torque over the tick turns it by that and the tick's length. A rotation set as a Quaternion is its turn about z,
// and degrees added to the rotation are its radians added.
PURR_TEST(identity_rigidbody2d_run_its_own_axes_and_torque)
{
    begin();
    Spinner s = {0};
    purr_entity at = {0};
    // What it turns in each tick's step, in degrees: 3 radians a second, then a quarter turn a second, then that and
    // 0.6 radians a second more, each over 0.02 seconds
    const float turned3 = 3 * 0.02f * radian, turned4 = 90 * 0.02f, turned5 = (90 + 0.6f * radian) * 0.02f;
    static const char *names[] = {"", "set to 90", "pushed", "turned", "set turning", "pushed turning", "set to 45", "turned by 45"};
    for (int t = 1; t <= 7; t++) {
        if (t > 1) purr_world_tick(&world);
        PURR_REQUIRE(find_Spinner(&s, &at) && s.ticks == t);
        (void)names;
        const float rotation = t <= 2 ? 90 : t == 3 ? 90 + turned3 : t == 4 ? 90 + turned3 + turned4
                             : t == 5 ? 90 + turned3 + turned4 + turned5 : t == 6 ? 45 : 90;
        PURR_CHECK(near_degrees("Spinner.rotation", t, s.rotation, rotation));
        const float spin = t == 3 ? 3 * radian : t == 4 ? 90 : t == 5 ? 90 + 0.6f * radian : 0;
        PURR_CHECK(near_degrees("Spinner.spin", t, s.spin, spin));
        // The push of its second tick: 1 up for that tick's step, which moves it 0.02 up, and stopped in its third
        PURR_CHECK(near2("Spinner.velocity", t, s.velocity, 0, t == 2 ? 1.0f : 0));
        const float up = t >= 2 ? 0.02f : 0;
        // Its own axes in the world, where it's at a quarter turn
        if (t == 1 || t == 2 || t == 7) {
            PURR_CHECK(near2("Spinner.there", t, s.there, 10, 1 + up));
            PURR_CHECK(near2("Spinner.here", t, s.here, 1, 0));
            PURR_CHECK(near2("Spinner.along", t, s.along, 0, 1));
        }
        // ...and at an eighth
        if (t == 6) {
            const float half = 0.70710678f;
            PURR_CHECK(near2("Spinner.there", t, s.there, 10 + half, up + half));
            PURR_CHECK(near2("Spinner.here", t, s.here, half, half));
            PURR_CHECK(near2("Spinner.along", t, s.along, half, half));
        }
        // The Body's own angle, in radians
        PURR_CHECK(fabsf(purr_get_Box2D_Body(&world, at).angle - rotation / radian) < 1e-3f);
    }
    purr_world_free(&world);
}

// Kinematic, which moves by its velocity and takes no push; Dynamic again with gravity; damping; sleep; the modes;
// frozen along x; out of the physics and back
PURR_TEST(identity_rigidbody2d_run_what_a_body_is)
{
    begin();
    Switches w = {0};
    purr_entity at = {0};
    purr_float2 out = {0, 0}; // Where it was taken out of the physics
    for (int t = 1; t <= 13; t++) {
        if (t > 1) purr_world_tick(&world);
        PURR_REQUIRE(find_Switches(&w, &at) && w.ticks == t);
        const Box2D_Body body = purr_get_Box2D_Body(&world, at);
        // Made Kinematic in its first tick, Dynamic again in its third
        PURR_CHECK(w.kinematic == (t <= 2));
        PURR_CHECK(w.dynamic == (t >= 3));
        PURR_CHECK(w.damping == (t >= 4 ? 0.5f : 0));
        // Asleep from the step of its fifth tick to its sixth's
        if (w.asleep != (t == 5)) printf("    Switches.asleep at its tick %d is %d\n", t, w.asleep);
        PURR_CHECK(w.asleep == (t == 5));
        switch (t) {
        // Kinematic, it goes at the speed it's given, and the push up is taken by nothing
        case 1: PURR_CHECK(near2("Switches.velocity", t, w.velocity, 1, 0)); break;
        case 2: PURR_CHECK(near2("Switches.velocity", t, w.velocity, 1, 0)); break;
        // Dynamic again at the speed it had, and pulled for a tick: 10 down a second for 0.02 seconds
        case 3: PURR_CHECK(near2("Switches.velocity", t, w.velocity, 1, -0.2f)); break;
        // Its damping of 0.5 slows it, a little in a tick: 1 / (1 + 0.005 * 0.5) in each of four substeps
        case 4: PURR_CHECK(near2("Switches.velocity", t, w.velocity, 0.990062f, -0.198012f)); break;
        // Frozen along x in its eighth tick as it's sent (1, 0): it goes nothing
        case 8: PURR_CHECK(near2("Switches.velocity", t, w.velocity, 0, 0)); break;
        // Out of the physics in its ninth and tenth ticks, sent (0, 1) as it went: it keeps that, where it was
        case 9:
            out = body.position;
            PURR_CHECK(near2("Switches.velocity", t, w.velocity, 0, 1));
            break;
        case 10:
            PURR_CHECK(near2("Switches.velocity", t, w.velocity, 0, 1));
            PURR_CHECK(body.position.x == out.x && body.position.y == out.y);
            break;
        // Back in its eleventh, going so, and its damping of 0.5 slows it as in its fourth
        case 11:
            PURR_CHECK(near2("Switches.velocity", t, w.velocity, 0, 0.990062f));
            PURR_CHECK(body.position.y > out.y + 0.019f);
            break;
        // Made Static and then `default`, which is Dynamic (above)
        case 12:
        case 13: break;
        // Put to sleep, it is still, and woken it stays so, as Unity's 2D body is
        default:
            if (!near2("Switches.velocity", t, w.velocity, 0, 0)) PURR_CHECK(false);
            break;
        }
        // Continuous, Freeze Rotation and Never Sleep, set in its seventh tick; Freeze Position X too in its eighth; none
        // from its ninth
        PURR_CHECK(body.bullet == (t >= 7));
        PURR_CHECK(body.fixedRotation == (t == 7 || t == 8));
        PURR_CHECK(body.lockPositionX == (t == 8) && !body.lockPositionY);
        PURR_CHECK(w.frozen == (t == 7 ? 4 : t == 8 ? 5 : 0));
        PURR_CHECK(body.sleepSpeed == (t >= 7 ? 0 : 0.05f));
        // Out of the physics in its ninth and tenth ticks, and Box2D's world without it
        PURR_CHECK(w.simulated == (t < 9 || t > 10) && body.paused == !w.simulated);
        PURR_CHECK(b2t_body_in(body.id) == w.simulated);
    }
    purr_world_free(&world);
}
