// The package's PurrRigidbody in a game written in C# (compiler/csharp/tests/identity-rigidbody, whose lowered Purr this
// is), run with the Box3D package: `GetComponent<PurrRigidbody>()` is the entity's Box3D.Body. Every number below is
// worked out by hand from the C#'s comments: a body of 2 kilograms (a cube of a meter, 2 kilograms a cubic meter,
// whose inertia is 2 * (1 + 1) / 12 = 1/3 about each axis), 50 ticks a second, no gravity until the code asks.
//
// A class's tick k reads what the step of tick k - 1 made of what it wrote then: its method that changes the
// PurrRigidbody runs before the package's step (the lowering's [Before(Box3D.PhysicsStages.Step)]), so what it writes is
// in its own tick's step. Were it after, every push would show a tick later.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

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
FIND(Weigher)

// Whether `v` is (x, y, z) to within what a step's float arithmetic leaves, saying what it is where it isn't
static bool near3(const char *what, const int tick, const purr_float3 v, const float x, const float y, const float z)
{
    const float e = 1e-4f;
    if (fabsf(v.x - x) <= e && fabsf(v.y - y) <= e && fabsf(v.z - z) <= e) return true;
    printf("    %s at its tick %d is (%.7g, %.7g, %.7g), not (%g, %g, %g)\n", what, tick, v.x, v.y, v.z, x, y, z);
    return false;
}

// Ticks until each class has run once: the scene's entities are made in the first tick, and their bodies in the
// step after
static void begin(void)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Kicker k = {0};
    for (int i = 0; i < 4 && !(find_Kicker(&k, NULL) && k.ticks == 1); i++) purr_world_tick(&world);
}

// Each ForceMode: an impulse divided by the mass, a change of speed that isn't, a force over the tick that is, an
// acceleration over the tick that isn't; then the velocity set whole. `after` is read after the step, by a method
// that says so ([After(PhysicsStages.Step)]): this tick's step, where `before` is the last one's.
PURR_TEST(identity_rigidbody_run_each_force_mode)
{
    begin();
    Kicker k = {0};
    PURR_REQUIRE(find_Kicker(&k, NULL) && k.ticks == 1);
    static const float before[][3] = {{0, 0, 0}, {0, 1, 0}, {0, 1, 3}, {0.5f, 1, 3}, {1, 1, 3}, {0, 0, 1}, {0, 0, 1}};
    for (int t = 1; t <= 7; t++) {
        if (t > 1) purr_world_tick(&world);
        PURR_REQUIRE(find_Kicker(&k, NULL) && k.ticks == t);
        PURR_CHECK(near3("Kicker.before", t, k.before, before[t - 1][0], before[t - 1][1], before[t - 1][2]));
        const int next = t < 7 ? t : 6;
        PURR_CHECK(near3("Kicker.after", t, k.after, before[next][0], before[next][1], before[next][2]));
    }
    purr_world_free(&world);
}

// A body turned a quarter about y has its z along the world's x: a push and a turn along its own z are the world's
// x; a torque's impulse turns it by its inertia's third, a torque over the tick by that and the tick's length
PURR_TEST(identity_rigidbody_run_its_own_axes_and_torque)
{
    begin();
    Spinner s = {0};
    for (int t = 1; t <= 6; t++) {
        if (t > 1) purr_world_tick(&world);
        PURR_REQUIRE(find_Spinner(&s, NULL) && s.ticks == t);
        // The push of its second tick, along the world's x, from its third on
        PURR_CHECK(near3("Spinner.moving", t, s.moving, t >= 3 ? 4.0f : 0, 0, 0));
        // The turn of its third tick, about the world's x, read in its fourth and set to nothing there; then 2 over
        // 1/3 about y, and 50 * 0.02 * 3 more
        const float spin_x = t == 4 ? 3.0f : 0;
        const float spin_y = t == 5 ? 6.0f : t == 6 ? 9.0f : 0;
        PURR_CHECK(near3("Spinner.spin", t, s.spin, spin_x, spin_y, 0));
    }
    purr_world_free(&world);
}

// Kinematic, gravity, drag, sleep and continuous collision, each read the tick after it is set
PURR_TEST(identity_rigidbody_run_what_a_body_is)
{
    begin();
    Switches w = {0};
    purr_entity at = {0};
    for (int t = 1; t <= 9; t++) {
        if (t > 1) purr_world_tick(&world);
        PURR_REQUIRE(find_Switches(&w, &at) && w.ticks == t);
        // Made kinematic in its second tick, dynamic again in its fourth
        PURR_CHECK(w.kinematic == (t == 3 || t == 4));
        // Pulled in the step of its fourth tick alone
        PURR_CHECK(w.pulled == (t == 5));
        PURR_CHECK(w.drag == (t >= 6 ? 0.5f : 0));
        // Asleep from the step of its sixth tick to its eighth's
        if (w.sleeping != (t == 7 || t == 8)) printf("    Switches.sleeping at its tick %d is %d\n", t, w.sleeping);
        PURR_CHECK(w.sleeping == (t == 7 || t == 8));
        switch (t) {
        case 1: PURR_CHECK(near3("Switches.moving", t, w.moving, 0, 0, 0)); break;
        // 2 along z; then stopped as it is made kinematic, and the push up taken by nothing
        case 2: PURR_CHECK(near3("Switches.moving", t, w.moving, 0, 0, 2)); break;
        case 3: PURR_CHECK(near3("Switches.moving", t, w.moving, 0, 0, 0)); break;
        // Kinematic, it goes at the speed it's given
        case 4: PURR_CHECK(near3("Switches.moving", t, w.moving, 1, 0, 0)); break;
        // Dynamic again and pulled for a tick: 10 down a second for 0.02 seconds
        case 5: PURR_CHECK(near3("Switches.moving", t, w.moving, 1, -0.2f, 0)); break;
        default: break;
        }
        // Its drag of 0.5 slows it, a little in a tick; asleep, it is still
        if (t == 6) PURR_CHECK(w.moving.x < 1 && w.moving.x > 0.98f && w.moving.y > -0.2f && w.moving.y < -0.19f);
        if (t >= 7) PURR_CHECK(near3("Switches.moving", t, w.moving, 0, 0, 0));
        // ContinuousDynamic, set every tick: a bullet
        PURR_CHECK(purr_get_Box3D_Body(&world, at).bullet);
    }
    purr_world_free(&world);
}

// Its mass and its center of mass, each read the tick after it is set: 4 kilograms take a push of 2 as half a meter
// a second, doubled they are 8, nothing is kept as 1e-7; its weight centered a meter along its x, it turns about that
// point a radian a second for a tick of 0.02 seconds, so its place goes round the center (31.01, 0, 0) from a meter
// before it; centered where its box puts it again, its center is automatic
PURR_TEST(identity_rigidbody_run_mass_and_center)
{
    begin();
    Weigher w = {0};
    const float turned_x = 31.01f - cosf(0.02f), turned_y = -sinf(0.02f);
    for (int t = 1; t <= 8; t++) {
        if (t > 1) purr_world_tick(&world);
        PURR_REQUIRE(find_Weigher(&w, NULL) && w.ticks == t);
        static const float mass[] = {2, 4, 8, 1e-7f, 2, 2, 2, 2};
        if (w.mass != mass[t - 1]) printf("    Weigher.mass at its tick %d is %.9g, not %.9g\n", t, w.mass, mass[t - 1]);
        PURR_CHECK(w.mass == mass[t - 1]);
        PURR_CHECK(w.automatic == (t <= 4 || t == 8));
        PURR_CHECK(near3("Weigher.moving", t, w.moving, t == 2 ? 0.5f : 0, 0, 0));
        if (t == 1) PURR_CHECK(near3("Weigher.at", t, w.at, 30, 0, 0));
        else if (t <= 5) PURR_CHECK(near3("Weigher.at", t, w.at, 30.01f, 0, 0));
        else PURR_CHECK(near3("Weigher.at", t, w.at, turned_x, turned_y, 0));
    }
    purr_world_free(&world);
}
