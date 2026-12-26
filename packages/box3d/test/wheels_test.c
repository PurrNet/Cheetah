// Cars on wheels (wheels.purr): each goes where Unity's went, its body and its wheels, from the same start and driven
// the same way, and each wheel holds up as much of it as Unity's; a car left alone stands still to the bit and sleeps,
// on a slope too, and one that's pushed all the while where it's parked doesn't creep; it's woken by its motor, by what's
// written into a wheel and by its ground going or moving, and by nothing else that's put into the world; a wheel that's
// off, masked from the ground or on a body of its own; what code asks of all a body's wheels; settings that aren't
// numbers; a match set back to a snapshot, and one whose cars are rolled on the tick's threads, have the same hashes
// tick by tick. Native and web pin the same hash. And what a wheel costs, awake and at rest.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wheels.h"
#include "purr/time.h"
#include "purr_test.h"

#ifdef BOX3D_TEST_JOBS
#include "purr/jobs.h"
#include "purr/platform.h"
#endif

// bridge.c
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
void b3t_keep(bool on);
int32_t b3t_wheels_rolled(void);
int32_t b3t_wheels_rested(void);
int32_t b3t_places_left(int32_t of);

// The ticks wheels_snapshot_replay hashes, from the 4th
#define WHEELS_HASH UINT64_C(0xdbc1162c48c39d89)
#define WHEELS_KINDS_HASH UINT64_C(0x516a590d9f2f22ba)

// Unity's fixed step
static const float DT = 0.02f;

static void start(purr_world *w, const Kind kind)
{
    b3t_check(true, true);
    b3t_forget();
    b3t_keep(true);
    purr_world_init(w, DT);
    w->Garage.kind = kind;
    purr_world_tick(w); // Which makes the car; the steps are counted from the next tick on, as Unity's were
}

static void steps(purr_world *w, const int count)
{
    for (int i = 0; i < count; i++) {
        purr_world_tick(w);
        (void)purr_world_hash(w);
    }
}

static Box3D_Body car(purr_world *w)
{
    return purr_get_Box3D_Body(w, w->Garage.car);
}

static purr_entity wheel_at(purr_world *w, const int index)
{
    return *(const purr_entity *)purr_list_at(w->Garage.wheels, index, sizeof(purr_entity));
}

static Box3D_Wheel wheel(purr_world *w, const int index)
{
    return purr_get_Box3D_Wheel(w, wheel_at(w, index));
}

typedef Box3D_WheelTurn wheel_turn;

static float apart(const purr_float3 a, const purr_float3 b)
{
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return sqrtf(x * x + y * y + z * z);
}

static bool near(const float a, const float b, const float within)
{
    return fabsf(a - b) <= within;
}

static bool finite(const purr_float3 p)
{
    return isfinite(p.x) && isfinite(p.y) && isfinite(p.z);
}

static bool finite_car(purr_world *w)
{
    const Box3D_Body b = car(w);
    bool ok = finite(b.position) && finite(b.velocity) && finite(b.angularVelocity) && isfinite(b.rotation.value.x) && isfinite(b.rotation.value.w);
    for (int32_t i = 0; i < purr_list_count(w->Garage.wheels); i++) {
        const Box3D_Wheel v = wheel(w, i);
        ok &= isfinite(v.spin) && isfinite(v.turned.angle) && isfinite(v.turned.by) && isfinite(v.compression) && isfinite(v.sprungMass) && isfinite(v.force) && isfinite(v.forwardSlip)
              && isfinite(v.sidewaysSlip) && finite(v.point) && finite(v.normal) && finite(v.forward);
    }
    return ok;
}

// Where Unity 6000.0.85f2 had each car after so many steps of 0.02 s, how fast it went and how fast its last wheel
// turned; and how far from there the package's may be, in meters, and in meters a second. A wheel's spin is given
// where it's steady: the tire of a wheel that's driven or goes fast swings about it from step to step, there and here.
typedef struct unity_car {
    Kind kind;
    int steps;
    purr_float3 position, velocity;
    float spin; // NAN where it swings
    float within, within_velocity;
} unity_car;

static const unity_car unitys[] = {
    // At rest on its springs, from 5 cm of play
    {Kind_Settle, 10, {0.0000f, 0.6486f, 0.0000f}, {0.000f, 0.001f, 0.000f}, 0, 0.002f, 0.003f},
    {Kind_Settle, 150, {0.0000f, 0.6492f, 0.0000f}, {0, 0, 0}, 0, 0.001f, 0.0001f},
    // Driven by its rear wheels from step 100, let go at 300, braked at 350
    {Kind_Drive, 150, {0.0000f, 0.6492f, 0.4919f}, {0.000f, 0.000f, 0.969f}, NAN, 0.01f, 0.02f},
    {Kind_Drive, 300, {0.0000f, 0.6492f, 7.7716f}, {0.000f, 0.000f, 3.860f}, NAN, 0.04f, 0.02f},
    {Kind_Drive, 350, {0.0000f, 0.6492f, 11.6271f}, {0.000f, 0.000f, 3.848f}, 9.61f, 0.04f, 0.005f},
    {Kind_Drive, 500, {0.0000f, 0.6492f, 12.9927f}, {0, 0, 0}, 0, 0.04f, 0.0005f},
    // Steered to one side at 250 and to the other at 400
    {Kind_Steer, 250, {0.0000f, 0.6492f, 4.3815f}, {0.000f, 0.000f, 2.901f}, NAN, 0.03f, 0.01f},
    {Kind_Steer, 350, {1.7193f, 0.6492f, 10.4418f}, {1.618f, 0.000f, 3.065f}, NAN, 0.04f, 0.01f},
    {Kind_Steer, 400, {3.7761f, 0.6492f, 13.4021f}, {2.487f, 0.000f, 2.812f}, NAN, 0.04f, 0.01f},
    {Kind_Steer, 500, {4.4338f, 0.6491f, 19.9285f}, {-1.188f, 0.000f, 3.094f}, 9.07f, 0.04f, 0.02f},
    // Down slopes, with the brakes on and off, and across one
    {Kind_Braked15, 100, {0.0000f, 0.6251f, 0.1754f}, {0, 0, 0}, 0, 0.002f, 0.001f},
    {Kind_Braked15, 300, {-0.0002f, 0.6249f, 0.1762f}, {0, 0, 0}, 0, 0.002f, 0.001f},
    {Kind_Free15, 100, {0.0000f, 0.6251f, 0.1754f}, {0, 0, 0}, 0, 0.002f, 0.001f},
    {Kind_Free15, 200, {-0.0001f, 0.6250f, 0.1758f}, {0, 0, 0}, 0, 0.002f, 0.001f},
    {Kind_Braked40, 50, {0.0003f, 0.4855f, 0.4314f}, {0, 0, 0}, 0, 0.002f, 0.002f},
    {Kind_Braked40, 300, {-0.0004f, 0.4838f, 0.4334f}, {0, 0, 0}, 0, 0.004f, 0.002f},
    {Kind_Across20, 50, {-0.3497f, 0.5631f, 0.0000f}, {-0.112f, -0.041f, 0.000f}, 0, 0.08f, 0.1f},
    {Kind_Across20, 300, {-0.3591f, 0.5596f, 0.0006f}, {-0.001f, -0.001f, 0.000f}, 0, 0.08f, 0.003f},
    // Its wheels spun by far more than their tires hold, with what they give the body given 0.7 m up it
    {Kind_Pushed, 120, {0.0000f, 0.6492f, 0.2287f}, {0.000f, 0.000f, 1.103f}, 160.29f, 0.01f, 0.01f},
    {Kind_Pushed, 160, {0.0000f, 0.6492f, 2.0270f}, {0.000f, 0.000f, 3.337f}, 446.75f, 0.03f, 0.01f},
    // Three wheels, six, two, and a center of mass of its own
    {Kind_Three, 20, {0.0000f, 0.6491f, 0.0000f}, {0.000f, 0.002f, 0.000f}, 0, 0.002f, 0.003f},
    {Kind_Three, 100, {0.0000f, 0.6492f, 0.0000f}, {0, 0, 0}, 0, 0.002f, 0.0005f},
    {Kind_Six, 20, {0.0000f, 0.6490f, 0.0000f}, {0.000f, 0.002f, 0.000f}, 0, 0.002f, 0.004f},
    {Kind_Six, 100, {0.0000f, 0.6493f, 0.0000f}, {0, 0, 0}, 0, 0.002f, 0.0005f},
    {Kind_LowAndBack, 20, {0.0000f, 0.6490f, 0.0000f}, {0.000f, 0.002f, 0.000f}, 0, 0.002f, 0.004f},
    {Kind_LowAndBack, 100, {0.0000f, 0.6492f, 0.0000f}, {0, 0, 0}, 0, 0.002f, 0.0005f},
    {Kind_Two, 20, {0.0000f, 0.6489f, 0.0000f}, {0.000f, 0.001f, 0.000f}, 0, 0.002f, 0.002f},
    {Kind_Two, 100, {0.0000f, 0.6489f, 0.0000f}, {0, 0, 0}, 0, 0.002f, 0.0005f},
    // Tipping over backwards, which its box's landing on the ground has a part in
    {Kind_PastTheWheels, 20, {-0.0004f, 0.6505f, -0.0666f}, {0.001f, -0.516f, -0.042f}, NAN, 0.02f, 0.1f},
    {Kind_PastTheWheels, 100, {0.0000f, 1.7877f, -1.6777f}, {0.000f, 0.150f, 0.043f}, NAN, 0.35f, 0.1f},
    // Dropped from 6 m on soft springs, to the end of their travel and back
    {Kind_Bottoms, 40, {0.0000f, 2.7823f, 0.0000f}, {0.000f, -7.848f, 0.000f}, 0, 0.08f, 0.001f},
    {Kind_Bottoms, 200, {-0.0070f, 0.6560f, -0.0036f}, {0.002f, 0.074f, -0.009f}, NAN, 0.04f, 0.05f},
    {Kind_Limited, 10, {0.0000f, 0.6486f, 0.0000f}, {0.000f, 0.001f, 0.000f}, 0, 0.002f, 0.003f},
    {Kind_Limited, 150, {0.0000f, 0.6492f, 0.0000f}, {0, 0, 0}, 0, 0.001f, 0.0001f},
    // On a loose plank, and on a kinematic slab that sets off sideways at step 50
    {Kind_Plank, 20, {0.0000f, 1.1491f, 0.0000f}, {0.000f, 0.002f, 0.000f}, 0, 0.002f, 0.003f},
    {Kind_Plank, 200, {0.0000f, 1.1492f, 0.0000f}, {0, 0, 0}, 0, 0.002f, 0.0005f},
    {Kind_Lift, 60, {0.1025f, 0.6486f, 0.0000f}, {0.943f, -0.005f, 0.000f}, 0, 0.02f, 0.1f},
    {Kind_Lift, 200, {2.9320f, 0.6492f, 0.0000f}, {1.000f, 0.000f, 0.000f}, 0, 0.02f, 0.001f},
    // Thrown sideways at 5 m/s, braked from 10 m/s with its wheels locked, and set rolling at 20 m/s in one step
    {Kind_Sideways, 60, {0.8109f, 0.6477f, 0.0000f}, {3.269f, -0.016f, 0.000f}, 0, 0.03f, 0.04f},
    {Kind_Sideways, 200, {1.2987f, 0.6492f, 0.0000f}, {0, 0, 0}, 0, 0.1f, 0.0005f},
    {Kind_Stops, 150, {0.0000f, 0.6484f, 26.3253f}, {0.000f, -0.003f, 4.140f}, 0, 0.04f, 0.01f},
    {Kind_Stops, 300, {0.0000f, 0.6492f, 27.7663f}, {0, 0, 0}, 0, 0.08f, 0.0005f},
    {Kind_Fast, 60, {0.0000f, 0.6506f, 3.9103f}, {0.000f, -0.003f, 19.468f}, 48.62f, 0.01f, 0.01f},
    {Kind_Fast, 200, {0.0000f, 0.6500f, 58.1119f}, {0.000f, 0.000f, 19.249f}, 47.99f, 0.02f, 0.005f},
};

PURR_TEST(box3d_wheels_go_as_unitys)
{
    purr_world w = {0};
    int at = 0;
    float worst = 0;
    for (size_t i = 0; i < sizeof unitys / sizeof unitys[0]; i++) {
        const unity_car *u = &unitys[i];
        if (i == 0 || u->kind != unitys[i - 1].kind) {
            purr_world_free(&w);
            start(&w, u->kind);
            at = 0;
        }
        steps(&w, u->steps - at);
        at = u->steps;
        const Box3D_Body b = car(&w);
        const float spin = wheel(&w, purr_list_count(w.Garage.wheels) - 1).spin;
        const float off = apart(b.position, u->position), off_velocity = apart(b.velocity, u->velocity);
        const float off_spin = isnan(u->spin) ? 0 : fabsf(spin - u->spin);
        // Its spin as closely as a hundredth of it, and a tenth of a radian a second, as the rim of a wheel goes 4 cm in one
        const bool same = off <= u->within && off_velocity <= u->within_velocity && off_spin <= 0.1f + 0.01f * fabsf(isnan(u->spin) ? 0 : u->spin);
        if (off > worst) worst = off;
        if (!same)
            printf("    car %d after %d steps: at (%.4f, %.4f, %.4f), %.4f m from Unity's; velocity (%.4f, %.4f, %.4f), %.4f off; spin %.3f, Unity's %.3f\n",
                   (int)u->kind, u->steps, (double)b.position.x, (double)b.position.y, (double)b.position.z, (double)off, (double)b.velocity.x,
                   (double)b.velocity.y, (double)b.velocity.z, (double)off_velocity, (double)spin, (double)u->spin);
        PURR_CHECK(same);
        PURR_CHECK(finite_car(&w));
    }
    printf("    %d places of Unity's cars, the farthest from one %.3f m\n", (int)(sizeof unitys / sizeof unitys[0]), (double)worst);
    purr_world_free(&w);
}

// How much of its body each wheel holds up, as Unity reads its sprungMass
PURR_TEST(box3d_wheels_share_the_weight)
{
    static const struct {
        Kind kind;
        int count;
        float share[6];
    } unity[] = {
        {Kind_Settle, 4, {375, 375, 375, 375}},
        {Kind_Three, 3, {400, 250, 250}},
        {Kind_Six, 6, {597.938f, 597.938f, 474.227f, 474.227f, 427.835f, 427.835f}},
        {Kind_LowAndBack, 4, {230.769f, 230.769f, 519.231f, 519.231f}},
        {Kind_PastTheWheels, 4, {375, 375, 375, 375}},
        {Kind_Two, 2, {128.571f, 171.429f}},
    };
    for (size_t i = 0; i < sizeof unity / sizeof unity[0]; i++) {
        purr_world w = {0};
        start(&w, unity[i].kind);
        steps(&w, 1);
        PURR_REQUIRE(purr_list_count(w.Garage.wheels) == unity[i].count);
        for (int k = 0; k < unity[i].count; k++) {
            const float share = wheel(&w, k).sprungMass;
            if (!near(share, unity[i].share[k], 0.01f)) printf("    car %d: wheel %d holds %.3f\n", (int)unity[i].kind, k, (double)share);
            PURR_CHECK(near(share, unity[i].share[k], 0.01f));
        }
        purr_world_free(&w);
    }
}

// Left alone, a car stands where it is to the bit, pressing the ground with just its weight, and sleeps; its wheels then
// cost a look each. On a slope too, with its brakes on or off, and across one
PURR_TEST(box3d_wheels_rest)
{
    static const Kind kinds[] = {Kind_Settle, Kind_Braked15, Kind_Free15, Kind_Braked40, Kind_Across20, Kind_Three, Kind_Two, Kind_Own};
    for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; i++) {
        purr_world w = {0};
        start(&w, kinds[i]);
        steps(&w, 400);
        const Box3D_Body before = car(&w);
        const int32_t rolled = b3t_wheels_rolled(), rested = b3t_wheels_rested();
        steps(&w, 100);
        const Box3D_Body after = car(&w);
        const int32_t count = (int32_t)purr_list_count(w.Garage.wheels);
        if (!before.asleep) printf("    car %d isn't asleep\n", (int)kinds[i]);
        PURR_CHECK(before.asleep && after.asleep);
        PURR_CHECK(memcmp(&before.position, &after.position, sizeof before.position) == 0);
        PURR_CHECK(memcmp(&before.rotation, &after.rotation, sizeof before.rotation) == 0);
        PURR_CHECK(b3t_wheels_rolled() == rolled && b3t_wheels_rested() == rested + 100 * count);
        float pressing = 0;
        for (int32_t k = 0; k < count; k++) {
            PURR_CHECK(wheel(&w, k).grounded);
            pressing += wheel(&w, k).force;
        }
        // Its weight, or as much of it as goes into the slope
        const float down = kinds[i] == Kind_Braked15 || kinds[i] == Kind_Free15 ? 0.965926f : kinds[i] == Kind_Braked40 ? 0.766044f : kinds[i] == Kind_Across20 ? 0.939693f : 1.0f;
        const float weight = before.mass * 9.81f * down;
        if (!near(pressing, weight, 0.01f * weight)) printf("    car %d presses with %.2f, not %.2f\n", (int)kinds[i], (double)pressing, (double)weight);
        PURR_CHECK(near(pressing, weight, 0.01f * weight));
        purr_world_free(&w);
    }
}

// Parked with its brakes on and pushed all the while, down the slope and across it, by less than its tires hold: it
// stays, where a tire that only dragged would let it creep a little every step
PURR_TEST(box3d_wheels_parked_and_pushed)
{
    purr_world w = {0};
    start(&w, Kind_Leaned);
    steps(&w, 200);
    const purr_float3 before = car(&w).position;
    steps(&w, 500);
    const float crept = apart(before, car(&w).position);
    printf("    in ten seconds of being pushed it crept %.6f m\n", (double)crept);
    PURR_CHECK(crept < 0.001f);
    purr_world_free(&w);
}

// A car at rest, asleep, 300 steps in
static void rest(purr_world *w, const Kind kind)
{
    start(w, kind);
    steps(w, 300);
    PURR_CHECK(car(w).asleep);
}

// What wakes a car, and what doesn't
PURR_TEST(box3d_wheels_wake)
{
    purr_world w = {0};
    // The ground goes: it falls
    rest(&w, Kind_Settle);
    w.Garage.raze = true;
    const float high = car(&w).position.y;
    steps(&w, 20);
    PURR_CHECK(!car(&w).asleep && car(&w).position.y < high - 0.3f && !wheel(&w, 0).grounded && !w.Garage.stands);
    purr_world_free(&w);

    // The ground is put lower
    rest(&w, Kind_Settle);
    Box3D_Body ground = purr_get_Box3D_Body(&w, w.Garage.ground);
    ground.position.y -= 1;
    purr_set_Box3D_Body(&w, w.Garage.ground, ground);
    steps(&w, 100);
    PURR_CHECK(near(car(&w).position.y, high - 1, 0.01f));
    purr_world_free(&w);

    // The ground gets thinner where it is, by its box's own size: the car comes down with its top
    rest(&w, Kind_Settle);
    Box3D_Box slab = purr_get_Box3D_Box(&w, w.Garage.ground);
    slab.size.y -= 0.5f;
    purr_set_Box3D_Box(&w, w.Garage.ground, slab);
    steps(&w, 100);
    PURR_CHECK(near(car(&w).position.y, high - 0.25f, 0.01f));
    purr_world_free(&w);

    // The plank under it is taken away: a car on a body that can move stays awake, as that body does
    start(&w, Kind_Plank);
    steps(&w, 300);
    PURR_CHECK(!car(&w).asleep && !purr_get_Box3D_Body(&w, w.Garage.under).asleep);
    w.Garage.raze = true;
    steps(&w, 200);
    PURR_CHECK(near(car(&w).position.y, high, 0.01f));
    purr_world_free(&w);

    // Its motor, its steering and its spring
    for (int what = 0; what < 3; what++) {
        rest(&w, Kind_Settle);
        Box3D_Wheel v = wheel(&w, 3);
        if (what == 0) v.motorTorque = 200;
        if (what == 1) v.steerAngle = 20;
        if (what == 2) v.spring = 60000;
        purr_set_Box3D_Wheel(&w, wheel_at(&w, 3), v);
        steps(&w, 1);
        PURR_CHECK(!car(&w).asleep);
        steps(&w, 100);
        if (what == 0) PURR_CHECK(!car(&w).asleep && car(&w).position.z > 0.05f); // On for as long as the motor is
        if (what == 1) PURR_CHECK(car(&w).asleep && near(car(&w).position.x, 0, 0.001f));
        purr_world_free(&w);
    }

    // Its brakes let go on a slope: held as it was, as Unity's is
    rest(&w, Kind_Braked15);
    const purr_float3 parked = car(&w).position;
    for (int k = 0; k < 4; k++) {
        Box3D_Wheel v = wheel(&w, k);
        v.brakeTorque = 0;
        purr_set_Box3D_Wheel(&w, wheel_at(&w, k), v);
    }
    steps(&w, 200);
    PURR_CHECK(apart(parked, car(&w).position) < 0.002f);
    purr_world_free(&w);

    // A wheel's spin, which is Unity's rotationSpeed: it turns until the ground has stopped it
    rest(&w, Kind_Settle);
    Box3D_Wheel spun = wheel(&w, 3);
    spun.spin = 50;
    purr_set_Box3D_Wheel(&w, wheel_at(&w, 3), spun);
    steps(&w, 1);
    PURR_CHECK(!car(&w).asleep && wheel(&w, 3).spin < 50 && wheel(&w, 3).turned.by > 0);
    steps(&w, 200);
    PURR_CHECK(car(&w).asleep);
    // ...unless it's off
    spun = wheel(&w, 3);
    spun.enabled = false;
    purr_set_Box3D_Wheel(&w, wheel_at(&w, 3), spun);
    steps(&w, 200);
    PURR_CHECK(car(&w).asleep);
    spun = wheel(&w, 3);
    spun.spin = 50;
    purr_set_Box3D_Wheel(&w, wheel_at(&w, 3), spun);
    steps(&w, 1);
    PURR_CHECK(car(&w).asleep);
    purr_world_free(&w);

    // The ground's filter, by which its wheels no longer meet it
    rest(&w, Kind_Settle);
    Box3D_CollisionFilter filter = purr_get_Box3D_CollisionFilter(&w, w.Garage.ground);
    filter.category = 0;
    filter.mask = 0;
    purr_set_Box3D_CollisionFilter(&w, w.Garage.ground, filter);
    steps(&w, 100);
    PURR_CHECK(!car(&w).asleep && car(&w).position.y < high - 1);
    purr_world_free(&w);

    // Nothing else: what it's written with that it had already
    rest(&w, Kind_Settle);
    purr_set_Box3D_Wheel(&w, wheel_at(&w, 1), wheel(&w, 1));
    steps(&w, 5);
    PURR_CHECK(car(&w).asleep);
    purr_world_free(&w);
}

// Code puts a car to sleep as it drives: its wheels stand still with it, and nothing written into them in the same tick
// wakes it in the next, though a motor that's on does
PURR_TEST(box3d_wheels_put_to_sleep)
{
    for (int motor = 0; motor < 2; motor++) {
        purr_world w = {0};
        start(&w, Kind_Fast);
        steps(&w, 60);
        PURR_CHECK(car(&w).velocity.z > 10 && wheel(&w, 0).spin > 25);
        const int32_t count = (int32_t)purr_list_count(w.Garage.wheels);
        for (int32_t k = 0; k < count; k++) {
            Box3D_Wheel v = wheel(&w, k);
            v.motorTorque = motor ? 100.0f : 0.0f;
            v.brakeTorque = 30;
            purr_set_Box3D_Wheel(&w, wheel_at(&w, k), v);
        }
        Box3D_Body body = car(&w);
        body.asleep = true;
        purr_set_Box3D_Body(&w, w.Garage.car, body);
        steps(&w, 1);
        const Box3D_Body slept = car(&w);
        PURR_CHECK(slept.asleep);
        for (int32_t k = 0; k < count; k++) PURR_CHECK(wheel(&w, k).spin == 0 && wheel(&w, k).turned.by == 0);
        steps(&w, 50);
        const Box3D_Body after = car(&w);
        PURR_CHECK(after.asleep == !motor && (motor || memcmp(&slept.position, &after.position, sizeof slept.position) == 0));
        purr_world_free(&w);
    }
}

// What code asks of a wheel: the ground it's on and its pose, the share it's said to hold and the shares worked out
// again, and how many small steps all of a body's wheels are taken in
PURR_TEST(box3d_wheels_asked)
{
    purr_world w = {0};
    start(&w, Kind_Asked);
    steps(&w, 11);
    // Wheel 1 said to hold 200, the others as they were
    PURR_CHECK(wheel(&w, 1).sprungMass == 200 && near(wheel(&w, 0).sprungMass, 375, 0.01f));
    steps(&w, 10);
    // All worked out again, but for wheel 3, whose share was said in the same step
    PURR_CHECK(near(wheel(&w, 1).sprungMass, 375, 0.01f) && wheel(&w, 3).sprungMass == 300);
    steps(&w, 10);
    for (int k = 0; k < 4; k++) {
        const Box3D_Wheel v = wheel(&w, k);
        PURR_CHECK(near(v.sprungMass, 375, 0.01f) && v.asks == 0);
        PURR_CHECK(v.substepSpeed == 3 && v.substepsBelow == 7 && v.substepsAbove == 2);
    }
    // The first wheel, front left: on the ground under it, facing ahead, as high as its radius less the give of the spring
    const Box3D_WheelGround on = w.Garage.on;
    PURR_CHECK(w.Garage.stands && purr_entity_equal(on.entity, w.Garage.ground) && purr_entity_equal(on.part, w.Garage.ground));
    PURR_CHECK(near(on.point.x, -0.8f, 1e-3f) && near(on.point.y, 0, 1e-4f) && near(on.point.z, 1.3f, 1e-3f));
    PURR_CHECK(on.normal.y == 1 && near(on.forward.z, 1, 1e-4f) && near(on.sideways.x, 1, 1e-4f) && on.force > 3000);
    // (the car leans a little yet, from what its wheels were said to hold)
    PURR_CHECK(near(w.Garage.at.x, -0.8f, 0.01f) && near(w.Garage.at.y, 0.4f, 0.003f) && near(w.Garage.at.z, 1.3f, 1e-3f));
    purr_world_free(&w);

    // Steered and rolled, as Unity's GetWorldPose has it at that step: the wheel's place, and its axle, which its rolling
    // doesn't turn
    start(&w, Kind_Steer);
    steps(&w, 500);
    const purr_quaternion q = w.Garage.turned;
    const purr_quaternion unity = {{-0.95810407f, 0.026486624f, -0.27886805f, -0.059729289f}};
    const purr_float3 axle = {1 - 2 * (q.value.y * q.value.y + q.value.z * q.value.z), 2 * (q.value.x * q.value.y + q.value.z * q.value.w),
                              2 * (q.value.x * q.value.z - q.value.y * q.value.w)};
    const purr_float3 theirs = {1 - 2 * (unity.value.y * unity.value.y + unity.value.z * unity.value.z),
                                2 * (unity.value.x * unity.value.y + unity.value.z * unity.value.w),
                                2 * (unity.value.x * unity.value.z - unity.value.y * unity.value.w)};
    PURR_CHECK(apart(w.Garage.at, (purr_float3){3.3665366f, 0.39799681f, 21.022873f}) < 0.04f);
    PURR_CHECK(apart(axle, theirs) < 0.01f);
    purr_world_free(&w);
}

// A wheel that's off holds nothing up and turns nothing, and the car leans on the others; one whose ray doesn't look for
// the ground's category finds none; a wheel on its body's own entity; a body that isn't moved by its wheels
PURR_TEST(box3d_wheels_off_and_masked)
{
    purr_world w = {0};
    rest(&w, Kind_Settle);
    Box3D_Wheel v = wheel(&w, 0);
    v.enabled = false;
    purr_set_Box3D_Wheel(&w, wheel_at(&w, 0), v);
    steps(&w, 100);
    v = wheel(&w, 0);
    PURR_CHECK(!v.grounded && v.sprungMass == 0 && v.spin == 0 && v.compression == 0 && v.force == 0);
    PURR_CHECK(near(wheel(&w, 1).sprungMass, 375, 0.01f)); // The others are said to hold what they did, as Unity has it
    PURR_CHECK(car(&w).rotation.value.x != 0);
    purr_world_free(&w);

    start(&w, Kind_Masked);
    steps(&w, 100);
    PURR_CHECK(!wheel(&w, 0).grounded && !w.Garage.stands && near(car(&w).position.y, 0.2f, 0.01f)); // On its box
    purr_world_free(&w);

    start(&w, Kind_Own);
    steps(&w, 100);
    PURR_CHECK(wheel(&w, 0).grounded && near(wheel(&w, 0).sprungMass, 1500, 0.01f) && near(car(&w).position.y, 0.65f, 0.01f));
    purr_world_free(&w);

    // Kinematic, it goes as it's told, and its wheels still find the ground and roll along it
    rest(&w, Kind_Settle);
    Box3D_Body b = car(&w);
    b.type = Box3D_BodyType_Kinematic;
    b.velocity = (purr_float3){0, 0, 4};
    purr_set_Box3D_Body(&w, w.Garage.car, b);
    steps(&w, 50);
    PURR_CHECK(near(car(&w).position.z, 4, 0.01f) && car(&w).position.y == b.position.y);
    printf("    a kinematic car at 4 m/s: its wheel %s, turning %.3f\n", wheel(&w, 2).grounded ? "on the ground" : "in the air", (double)wheel(&w, 2).spin);
    PURR_CHECK(wheel(&w, 2).grounded && near(wheel(&w, 2).spin, 10, 0.3f));
    purr_world_free(&w);
}

// A wheel that's FiltersAsBody meets what its body's CollisionFilter says from the step after it's set, asleep or not, but
// for what code gave the wheel itself
PURR_TEST(box3d_wheels_filter_as_body)
{
    purr_world w = {0};
    start(&w, Kind_Follows);
    steps(&w, 49);
    for (int i = 0; i < 4; i++) PURR_CHECK(wheel(&w, i).grounded && wheel(&w, i).category == 2 && wheel(&w, i).mask == -1);
    steps(&w, 48);
    PURR_CHECK(wheel(&w, 3).grounded && wheel(&w, 3).mask == 4 && wheel(&w, 2).category == 1);
    steps(&w, 4);
    PURR_CHECK(!wheel(&w, 0).grounded && wheel(&w, 0).category == 8 && wheel(&w, 0).mask == ~4LL);
    PURR_CHECK(!wheel(&w, 2).grounded && wheel(&w, 2).category == 1 && wheel(&w, 2).mask == ~4LL); // Its category alone is its own
    PURR_CHECK(wheel(&w, 3).grounded && wheel(&w, 3).category == 8 && wheel(&w, 3).mask == 4);
    purr_world_free(&w);
}

// A wheel whose entity is off (Unity's object turned off) is out of its car as one that's off itself is, from the step
// after it was, and back as it was before once it's on again; and that wakes the car, which was at rest
PURR_TEST(box3d_wheels_entity_off)
{
    purr_world w = {0}, set = {0};
    rest(&w, Kind_Settle);
    rest(&set, Kind_Settle);
    Box3D_Wheel v = wheel(&set, 0);
    v.enabled = false;
    w.Garage.off = wheel_at(&w, 0);
    steps(&w, 1); // Off as its queue ends
    PURR_CHECK(car(&w).asleep && !wheel(&w, 0).off);
    b3t_forget(); // (one match after another in the one package)
    steps(&w, 1);
    PURR_CHECK(!car(&w).asleep && wheel(&w, 0).off && wheel(&w, 0).enabled);
    steps(&w, 99);
    b3t_forget();
    purr_set_Box3D_Wheel(&set, wheel_at(&set, 0), v);
    steps(&set, 100);
    const Box3D_Wheel off = wheel(&w, 0);
    PURR_CHECK(!off.grounded && off.sprungMass == 0 && off.spin == 0 && off.compression == 0 && off.force == 0);
    PURR_CHECK(memcmp(&(purr_float3){car(&w).position.x, car(&w).position.y, car(&w).position.z}, &(purr_float3){car(&set).position.x, car(&set).position.y, car(&set).position.z}, sizeof(purr_float3)) == 0);
    PURR_CHECK(car(&w).position.y < 0.6f);
    b3t_forget();
    w.Garage.back = wheel_at(&w, 0);
    steps(&w, 400);
    PURR_CHECK(!wheel(&w, 0).off && wheel(&w, 0).grounded && near(wheel(&w, 0).sprungMass, 375, 0.01f) && near(car(&w).position.y, 0.65f, 0.01f));
    PURR_CHECK(car(&w).asleep);
    purr_world_free(&w);
    purr_world_free(&set);
}

// Between two ticks a wheel is seen turning the way it goes, past half a turn and round by round, however fast it is
PURR_TEST(box3d_wheels_seen_turning)
{
    static purr_views views;
    static purr_local local;
    purr_world w = {0}, before = {0};
    purr_local_init(&local);
    start(&w, Kind_Fast); // At 20 m/s from its 50th step, its wheels turning 50 radians a second, one a step
    float turns = 0;
    int rounds = 0;
    for (int i = 0; i < 120; i++) {
        purr_world_copy(&before, &w);
        steps(&w, 1);
        const wheel_turn from = wheel(&before, 0).turned, to = wheel(&w, 0).turned;
        PURR_CHECK(fabsf(to.angle) <= 3.1416f);
        purr_frame(&w, &before, 0.25f, NULL, NULL, 1.0f, &local, &views);
        PURR_CHECK(near(local.Seen.angle, from.angle + to.by * 0.25f, 1.0e-4f));
        rounds += to.angle < from.angle - 3;
        turns = to.by;
    }
    PURR_CHECK(near(turns, 1, 0.1f) && rounds > 5);
    // Four times as fast, more than half a turn a step
    Box3D_Wheel v = wheel(&w, 0);
    v.motorTorque = 0;
    v.spin = 250;
    v.enabled = true;
    v.center.y = 50; // In the air, where nothing slows it but itself
    purr_set_Box3D_Wheel(&w, wheel_at(&w, 0), v);
    steps(&w, 1);
    for (int i = 0; i < 20; i++) {
        purr_world_copy(&before, &w);
        steps(&w, 1);
        const wheel_turn from = wheel(&before, 0).turned, to = wheel(&w, 0).turned;
        PURR_CHECK(to.by > 3.3f);
        purr_frame(&w, &before, 0.5f, NULL, NULL, 1.0f, &local, &views);
        PURR_CHECK(near(local.Seen.angle, from.angle + to.by * 0.5f, 1.0e-4f));
    }
    // A tick that didn't step it, as the match's time scale or HoldFar may say, shows it standing
    purr_world_copy(&before, &w);
    purr_frame(&w, &before, 0.5f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(wheel(&w, 0).turned.by > 3.3f && local.Seen.angle == wheel(&w, 0).turned.angle);
    purr_local_free(&local);
    purr_world_free(&before);
    purr_world_free(&w);
}

// Settings that aren't numbers, and ones far out of any use, in every setting a wheel has: nothing of the match is
// anything but a number after, and the car's still there
PURR_TEST(box3d_wheels_bad_numbers)
{
    static const float bad[] = {NAN, INFINITY, -INFINITY, 3.0e38f, -3.0e38f, 1.0e20f, -1.0f, 0.0f, 1.0e-40f};
    const size_t settings = offsetof(Box3D_Wheel, category) / sizeof(float);
    int tried = 0;
    for (size_t f = 0; f < settings; f++) {
        for (size_t k = 0; k < sizeof bad / sizeof bad[0]; k++) {
            purr_world w = {0};
            start(&w, Kind_Steer);
            w.Garage.step = 90; // It sets off at once, and is steered
            steps(&w, 2);
            Box3D_Wheel v = wheel(&w, 1);
            memcpy((uint8_t *)&v + f * sizeof(float), &bad[k], sizeof(float));
            purr_set_Box3D_Wheel(&w, wheel_at(&w, 1), v);
            steps(&w, 30);
            if (!finite_car(&w)) printf("    setting %d as %g left something that isn't a number\n", (int)f, (double)bad[k]);
            PURR_CHECK(finite_car(&w));
            purr_world_free(&w);
            tried++;
        }
    }
    // And what the last step left, as a match's own state can be written too
    for (size_t f = offsetof(Box3D_Wheel, turned) / sizeof(float); f < sizeof(Box3D_Wheel) / sizeof(float); f++) {
        for (size_t k = 0; k < 4; k++) {
            purr_world w = {0};
            start(&w, Kind_Steer);
            w.Garage.step = 90;
            steps(&w, 2);
            Box3D_Wheel v = wheel(&w, 1);
            memcpy((uint8_t *)&v + f * sizeof(float), &bad[k], sizeof(float));
            ((uint8_t *)&v)[offsetof(Box3D_Wheel, grounded)] &= 1; // A match's bool is one or the other
            ((uint8_t *)&v)[offsetof(Box3D_Wheel, rolled)] &= 1;
            purr_set_Box3D_Wheel(&w, wheel_at(&w, 1), v);
            steps(&w, 5);
            if (!finite_car(&w)) printf("    state %d as %g left something that isn't a number\n", (int)f, (double)bad[k]);
            PURR_CHECK(finite_car(&w));
            purr_world_free(&w);
            tried++;
        }
    }
    printf("    %d of them\n", tried);
}

// The same ticks from a snapshot: the same hashes, with what the package kept and without; at rest too, and as it's
// woken by its motor
PURR_TEST(box3d_wheels_snapshot_replay)
{
    enum { TICKS = 500, LATE = 90 };
    static uint64_t went[TICKS];
    purr_world w = {0}, saved = {0}, late = {0};
    start(&w, Kind_Mixed);
    steps(&w, 2);
    purr_world_copy(&saved, &w);
    uint64_t sequence = 0;
    for (int i = 0; i < TICKS; i++) {
        if (i == LATE) {
            PURR_CHECK(car(&w).asleep);
            purr_world_copy(&late, &w);
        }
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
        sequence = purr_hash_more(sequence, &went[i], sizeof went[i]);
    }
    printf("    the car's %d ticks hash to %016llx\n", TICKS, (unsigned long long)sequence);
    PURR_CHECK(sequence == WHEELS_HASH);
    for (int round = 0; round < 4; round++) {
        b3t_keep(round % 2 == 0);
        const int from = round < 2 ? 0 : LATE;
        purr_world b = {0};
        purr_world_copy(&b, round < 2 ? &saved : &late);
        for (int i = from; i < TICKS; i++) {
            purr_world_tick(&b);
            if (purr_world_hash(&b) != went[i]) printf("    round %d: tick %d came out different\n", round, i);
            PURR_REQUIRE(purr_world_hash(&b) == went[i]);
        }
        purr_world_free(&b);
    }
    b3t_keep(true);
    purr_world_free(&late);
    purr_world_free(&saved);
    purr_world_free(&w);
}

// Every way there is of driving here, a car each: what makes the step faster leaves each tick of them as it was, to the bit
PURR_TEST(box3d_wheels_every_kind)
{
    enum { TICKS = 240 };
    uint64_t sequence = 0;
    for (int kind = 0; kind < Kind_Many; kind++) {
        purr_world w = {0};
        start(&w, (Kind)kind);
        for (int i = 0; i < TICKS; i++) {
            purr_world_tick(&w);
            const uint64_t hash = purr_world_hash(&w);
            sequence = purr_hash_more(sequence, &hash, sizeof hash);
        }
        purr_world_free(&w);
    }
    printf("    the %d kinds' ticks hash to %016llx\n", (int)Kind_Many, (unsigned long long)sequence);
    PURR_CHECK(sequence == WHEELS_KINDS_HASH);
}

#ifdef BOX3D_TEST_JOBS
// Sixty-four cars rolled on the tick's threads, many at once: each tick's hash is one thread's
PURR_TEST(box3d_wheels_on_threads)
{
    enum { TICKS = 300 };
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to compare\n");
        return;
    }
    purr_world a = {0}, b = {0};
    start(&a, Kind_Many);
    purr_world_free(&a);
    purr_world_init(&a, DT);
    purr_world_init(&b, DT);
    a.Garage.kind = b.Garage.kind = Kind_Many;
    a.Garage.cars = b.Garage.cars = 64;
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&a);
        purr_world_tick_on(&b, jobs);
        if (purr_world_hash(&a) != purr_world_hash(&b)) printf("    tick %d came out different\n", i);
        PURR_REQUIRE(purr_world_hash(&a) == purr_world_hash(&b));
    }
    purr_world_free(&a);
    purr_world_free(&b);
}

// What a wheel costs in a tick, on one thread, as its car is driven and as it sleeps; with WHEELS_CARS, that many cars.
// Nothing's checked but what wheels at rest are left out of, as times are the machine's
PURR_TEST(box3d_wheels_cost)
{
    enum { TICKS = 100 };
    const char *said = getenv("WHEELS_CARS");
    const int cars = said ? atoi(said) : 100;
    b3t_check(false, false); // Timed: as a match runs it
    b3t_forget();
    b3t_keep(true);
    purr_world w = {0}, kept = {0};
    purr_world_init(&w, DT);
    w.Garage.kind = Kind_Many;
    w.Garage.cars = cars;
    static purr_profile profile;
    const purr_jobs alone = {.threads = 1, .profile = &profile};
    for (int part = 0; part < 2; part++) {
        // Asleep from step 60 or so to step 100, and driving from there on
        while (w.Garage.step < (part == 0 ? 60 : 150)) steps(&w, 1);
        const int ticks = part == 0 ? 30 : TICKS;
        const int32_t rolled = b3t_wheels_rolled(), left = b3t_places_left(2);
        purr_profile_clear(&profile);
        double took = 0;
        for (int i = 0; i < ticks; i++) {
            const uint64_t began = purr_time_now_ns();
            purr_world_tick_on(&w, &alone);
            took += (double)(purr_time_now_ns() - began) / 1e3 / ticks;
            purr_world_copy(&kept, &w); // Kept and hashed as a match's is after every tick
            (void)purr_world_hash(&w);
        }
        double of_wheels = 0;
        for (uint32_t k = 0; k < profile.systems.count; k++) {
            const char *name = profile.systems.items[k].name;
            if (strstr(name, "Wheel")) {
                of_wheels += profile.systems.items[k].total * 1e3 / ticks;
                if (getenv("WHEELS_SYSTEMS")) printf("        %-24s %.2f us\n", name, profile.systems.items[k].total * 1e3 / ticks);
            }
        }
        printf("    %d cars %s: the tick %.1f us, its wheels %.1f us, %.3f us a wheel\n", cars, part == 0 ? "asleep" : "driven", took, of_wheels,
               of_wheels / (cars * 4));
        // At rest none of them is rolled, and none is read for what's set of it: its chunk is as it was found
        if (part == 0) PURR_CHECK(b3t_wheels_rolled() == rolled && b3t_places_left(2) >= left + ticks / 2);
        else PURR_CHECK(b3t_wheels_rolled() == rolled + cars * 4 * ticks);
    }
    purr_world_free(&kept);
    purr_world_free(&w);
}
#endif

// For whoever compares a car with Unity's step by step: WHEELS_KIND, the steps to go and how often to say
PURR_TEST(box3d_wheels_print)
{
    const char *only = getenv("WHEELS_KIND"), *count = getenv("WHEELS_STEPS");
    if (!only || !count) return;
    purr_world w = {0};
    start(&w, (Kind)atoi(only));
    for (int i = 0; i <= atoi(count); i++) {
        const Box3D_Body b = car(&w);
        printf("b %d %.8g %.8g %.8g %.8g %.8g %.8g %.8g %.8g %.8g %.8g %.8g %.8g %.8g %d\n", i, (double)b.position.x, (double)b.position.y,
               (double)b.position.z, (double)b.rotation.value.x, (double)b.rotation.value.y, (double)b.rotation.value.z, (double)b.rotation.value.w,
               (double)b.velocity.x, (double)b.velocity.y, (double)b.velocity.z, (double)b.angularVelocity.x, (double)b.angularVelocity.y,
               (double)b.angularVelocity.z, b.asleep);
        for (int32_t k = 0; k < purr_list_count(w.Garage.wheels); k++) {
            const Box3D_Wheel v = wheel(&w, k);
            printf(" w %d %.8g %.8g %.8g %d %.8g %.8g %.8g\n", (int)k, (double)v.spin, (double)v.compression, (double)v.sprungMass, v.grounded,
                   (double)v.force, (double)v.forwardSlip, (double)v.sidewaysSlip);
        }
        steps(&w, 1);
    }
    purr_world_free(&w);
}
