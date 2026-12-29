// Cars driven by their pedals (vehicles.purr, DriveCar): each setting is what it says, in meters a second and degrees, on
// any car. How fast it gets away, what it tops out at, how it stops, reverses, steers, slides and leans, and that a
// parked one stays where it is. Native and web pin the same hash. And what a car costs beside its wheels.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "pedals.h"
#include "purr_test.h"

#ifdef BOX3D_TEST_JOBS
#include "purr/jobs.h"
#endif

// bridge.c
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
void b3t_keep(bool on);

static const float DT = 1.0f / 60.0f;

#define PEDALS_HASH UINT64_C(0x254f330b11043504)

static void start(purr_world *w)
{
    b3t_check(true, true);
    b3t_forget();
    b3t_keep(true);
    purr_world_init(w, DT);
    w->Track.settings.antiRoll = 0;
}

static void steps(purr_world *w, const int count)
{
    for (int i = 0; i < count; i++) purr_world_tick(w);
}

static Box3D_Body car(purr_world *w)
{
    return purr_get_Box3D_Body(w, w->Track.car);
}

static float speed(purr_world *w)
{
    return purr_get_Racer(w, w->Track.car).speed;
}

static float yaw(purr_world *w)
{
    const purr_float4 v = car(w).rotation.value;
    return atan2f(2 * (v.w * v.y + v.x * v.z), 1 - 2 * (v.y * v.y + v.x * v.x));
}

// How far the car leans over, in radians, either way
static float lean(purr_world *w)
{
    const purr_float4 v = car(w).rotation.value;
    return fabsf(asinf(2 * (v.x * v.y + v.w * v.z)));
}

static bool near(const char *what, const float is, const float wanted, const float within)
{
    if (fabsf(is - wanted) <= within) return true;
    printf("    %s: %.4f, and %.4f was wanted, within %.4f\n", what, (double)is, (double)wanted, (double)within);
    return false;
}

// It gets away at its acceleration, and goes at its top speed and no faster, whatever slows its body; backwards likewise
PURR_TEST(pedals_speeds)
{
    purr_world w = {0};
    start(&w);
    w.Track.settings.topSpeed = 25;
    w.Track.settings.reverseSpeed = 6;
    w.Track.settings.acceleration = 8;
    steps(&w, 60);
    w.Track.pedals.throttle = 1;
    steps(&w, 30);
    PURR_CHECK(near("half a second of 8 m/s2", speed(&w), 4, 0.5f));
    steps(&w, 900);
    PURR_CHECK(near("top speed", speed(&w), 25, 0.1f));
    PURR_CHECK(near("...which is the body's", car(&w).velocity.z, 25, 0.1f));

    // The pedal the other way brakes it first, then it goes back
    w.Track.pedals.throttle = -1;
    steps(&w, 60);
    PURR_CHECK(speed(&w) < 16 && speed(&w) > 5);
    steps(&w, 600);
    PURR_CHECK(near("backwards", speed(&w), -6, 0.1f));

    // More than a whole pedal is a whole one, and what is no number is none
    w.Track.pedals.throttle = 50;
    steps(&w, 1200);
    PURR_CHECK(near("top speed again", speed(&w), 25, 0.1f));
    w.Track.pedals = (Vehicles_CarPedals){.throttle = NAN, .steer = NAN, .brake = NAN};
    w.Track.settings.topSpeed = 0;
    steps(&w, 1200);
    PURR_CHECK(near("nobody at the pedals", speed(&w), 0, 0.001f));
    purr_world_free(&w);
}

// The brake takes its braking off its speed every second, to a stop, and let go it holds still there and sleeps
PURR_TEST(pedals_brake)
{
    purr_world w = {0};
    start(&w);
    w.Track.settings.braking = 10;
    steps(&w, 60);
    w.Track.pedals.throttle = 1;
    steps(&w, 240);
    const float fast = speed(&w);
    PURR_CHECK(fast > 15);
    w.Track.pedals = (Vehicles_CarPedals){.throttle = 1, .brake = 1}; // The brake goes before the gas
    steps(&w, 60);
    // ...and the body's damping besides, a tenth of its speed a second
    PURR_CHECK(near("a second of 10 m/s2", fast - speed(&w), 10 + 0.1f * (fast - 5), 1.0f));
    steps(&w, 120);
    PURR_CHECK(near("stopped, still rocking on its springs", speed(&w), 0, 0.01f));
    w.Track.pedals = (Vehicles_CarPedals){0};
    steps(&w, 120);
    const float at = car(&w).position.z;
    PURR_CHECK(car(&w).asleep);
    steps(&w, 120);
    PURR_CHECK(car(&w).position.z == at);
    w.Track.pedals.throttle = 1;
    steps(&w, 30);
    PURR_CHECK(!car(&w).asleep && speed(&w) > 2);
    purr_world_free(&w);
}

// Left alone on a slope it stays; let roll, it slows down by itself
PURR_TEST(pedals_parked)
{
    purr_world w = {0};
    start(&w);
    w.Track.slope = 15;
    steps(&w, 120);
    const purr_float3 at = car(&w).position;
    steps(&w, 600);
    const purr_float3 now = car(&w).position;
    PURR_CHECK(near("parked on 15 degrees", hypotf(now.z - at.z, now.y - at.y), 0, 0.02f));
    w.Track.pedals.throttle = 1; // Uphill
    steps(&w, 120);
    PURR_CHECK(speed(&w) > 5);
    purr_world_free(&w);
}

// Above zero is to the right, from where the driver sits (a car faces +z, so its right is -x). Its wheels turn as fast as
// they're to and as far, and less far the faster it goes
PURR_TEST(pedals_steer)
{
    purr_world w = {0};
    start(&w);
    w.Track.settings.steerAngle = 30;
    w.Track.settings.steerAngleAtTopSpeed = 5;
    w.Track.settings.steerSpeed = 90;
    w.Track.settings.topSpeed = 20;
    steps(&w, 60);
    w.Track.pedals.steer = 1;
    steps(&w, 10);
    const purr_entity front = *(const purr_entity *)purr_list_at(w.Track.wheels, 0, sizeof(purr_entity));
    const purr_entity rear = *(const purr_entity *)purr_list_at(w.Track.wheels, 2, sizeof(purr_entity));
    PURR_CHECK(near("after 10 of 90 degrees a second", purr_get_Box3D_Wheel(&w, front).steerAngle, -15, 0.01f));
    steps(&w, 30);
    PURR_CHECK(near("as far as they go", purr_get_Box3D_Wheel(&w, front).steerAngle, -30, 0.01f));
    PURR_CHECK(purr_get_Box3D_Wheel(&w, rear).steerAngle == 0);
    w.Track.pedals.throttle = 0.3f;
    steps(&w, 60);
    PURR_CHECK(yaw(&w) < -0.05f && car(&w).position.x < 0);

    w.Track.pedals = (Vehicles_CarPedals){.throttle = 1};
    steps(&w, 900);
    w.Track.pedals.steer = -1;
    steps(&w, 20);
    PURR_CHECK(near("at top speed", purr_get_Box3D_Wheel(&w, front).steerAngle, 5, 0.6f));
    purr_world_free(&w);
}

// The handbrake locks the wheels that don't steer: in a turn the tail comes round, and the car goes on
// sideways
PURR_TEST(pedals_handbrake)
{
    float went[2], askew[2];
    for (int pulled = 0; pulled < 2; pulled++) {
        purr_world w = {0};
        start(&w);
        w.Track.grip = 10.5f; // Godot's own, which a brake alone never slides
        steps(&w, 60);
        w.Track.pedals.throttle = 1;
        steps(&w, 180);
        w.Track.pedals = (Vehicles_CarPedals){.steer = 1, .handbrake = pulled};
        steps(&w, 30);
        const purr_entity front = *(const purr_entity *)purr_list_at(w.Track.wheels, 0, sizeof(purr_entity));
        const purr_entity rear = *(const purr_entity *)purr_list_at(w.Track.wheels, 2, sizeof(purr_entity));
        const float held = purr_get_Box3D_Wheel(&w, rear).brakeTorque, free = purr_get_Box3D_Wheel(&w, front).brakeTorque;
        PURR_CHECK(pulled ? held > 4 * free : held == free);
        went[pulled] = hypotf(car(&w).velocity.x, car(&w).velocity.z);
        askew[pulled] = acosf(fmaxf(fminf(speed(&w) / went[pulled], 1), -1));
        w.Track.pedals = (Vehicles_CarPedals){0}; // Let go, they roll again
        steps(&w, 2);
        PURR_CHECK(purr_get_Box3D_Wheel(&w, rear).brakeTorque == purr_get_Box3D_Wheel(&w, front).brakeTorque);
        purr_world_free(&w);
    }
    printf("    half a second into a turn at %.1f m/s it faces %.2f radians off the way it goes, and on the handbrake %.2f at %.1f\n",
           (double)went[0], (double)askew[0], (double)askew[1], (double)went[1]);
    PURR_CHECK(askew[0] < 0.2f && askew[1] > 0.6f);
    PURR_CHECK(went[1] > went[0] / 2); // It slides on: it isn't stopped dead
}

// The most a car leans in the same turn
static float most_lean(const float anti_roll, const float stiffness)
{
    purr_world w = {0};
    start(&w);
    w.Track.settings.antiRoll = anti_roll;
    w.Track.settings.steerAngle = 5; // No wheel leaves the road
    w.Track.stiffness = stiffness;
    w.Track.rollInfluence = 1;
    steps(&w, 60);
    w.Track.pedals.throttle = 0.6f;
    steps(&w, 150);
    w.Track.pedals.steer = 1;
    float most = 0;
    for (int i = 0; i < 90; i++) {
        steps(&w, 1);
        most = fmaxf(most, lean(&w));
    }
    PURR_CHECK(isfinite(car(&w).position.x));
    purr_world_free(&w);
    return most;
}

// Bars between its wheels hold it level, however stiff they're said to be; what's pressed down holds more of a turn
PURR_TEST(pedals_anti_roll_and_downforce)
{
    const float loose = most_lean(0, 20), barred = most_lean(1, 20), stiffest = most_lean(1000, 20);
    printf("    leans %.3f radians, %.3f with its bars and %.3f with the stiffest\n", (double)loose, (double)barred, (double)stiffest);
    PURR_CHECK(loose > 0.02f && barred < loose * 0.75f && stiffest < loose);

    float sunk[2], gave = 0;
    for (int pressed = 0; pressed < 2; pressed++) {
        purr_world w = {0};
        start(&w);
        w.Track.settings.topSpeed = 25;
        w.Track.settings.downforce = (float)pressed;
        steps(&w, 60);
        const float rest = car(&w).position.y;
        w.Track.pedals.throttle = 1;
        steps(&w, 900);
        sunk[pressed] = rest - car(&w).position.y;
        gave = 0.8f - rest; // Its wheels hang 0.8 m under it
        purr_world_free(&w);
    }
    // At top speed it's pressed down with its own weight once more, so its springs give as much again as at rest
    PURR_CHECK(near("without downforce", sunk[0], 0, 0.01f));
    PURR_CHECK(near("with its weight again", sunk[1], gave, 0.015f));
}

// The match set back to a snapshot plays the same, and every machine has these ticks
PURR_TEST(pedals_replay)
{
    enum { TICKS = 480 };
    static uint64_t went[TICKS];
    purr_world w = {0}, saved = {0}, b = {0};
    start(&w);
    w.Track.cars = 3;
    w.Track.settings.antiRoll = 0.5f;
    w.Track.settings.downforce = 0.5f;
    purr_world_tick(&w);
    purr_world_copy(&saved, &w);
    uint64_t sequence = 0;
    for (int part = 0; part < 2; part++) {
        purr_world *on = part == 0 ? &w : &b;
        if (part == 1) purr_world_copy(&b, &saved);
        for (int i = 0; i < TICKS; i++) {
            on->Track.pedals = (Vehicles_CarPedals){.throttle = i < 200 ? 1 : i < 300 ? 0 : -1, .steer = i > 120 && i < 260 ? 0.7f : -0.2f,
                                                    .brake = i > 270 && i < 290 ? 0.8f : 0, .handbrake = i > 200 && i < 240};
            purr_world_tick(on);
            const uint64_t hash = purr_world_hash(on);
            if (part == 1) PURR_REQUIRE(hash == went[i]);
            went[i] = hash;
            if (part == 0) sequence = purr_hash_more(sequence, &hash, sizeof hash);
        }
    }
    printf("    the cars' %d ticks hash to %016llx\n", TICKS, (unsigned long long)sequence);
    PURR_CHECK(sequence == PEDALS_HASH);
    purr_world_free(&b);
    purr_world_free(&saved);
    purr_world_free(&w);
}

// What a hundred cars cost in a tick on one thread, parked and driven. Times are the machine's, so nothing's checked
#ifdef BOX3D_TEST_JOBS
PURR_TEST(pedals_cost)
{
    enum { CARS = 100, TICKS = 100 };
    purr_world w = {0};
    start(&w);
    b3t_check(false, false); // Timed: as a match runs it
    w.Track.cars = CARS;
    w.Track.settings.antiRoll = 0.5f;
    static purr_profile profile;
    const purr_jobs alone = {.threads = 1, .profile = &profile};
    for (int part = 0; part < 2; part++) {
        w.Track.pedals = (Vehicles_CarPedals){.throttle = part == 0 ? 0 : 1, .steer = part == 0 ? 0 : 0.2f};
        steps(&w, 180);
        purr_profile_clear(&profile);
        for (int i = 0; i < TICKS; i++) purr_world_tick_on(&w, &alone);
        double cars = 0, wheels = 0;
        for (uint32_t k = 0; k < profile.systems.count; k++) {
            const char *name = profile.systems.items[k].name;
            const double took = profile.systems.items[k].total * 1e3 / TICKS;
            if (strstr(name, "Racers")) cars += took;
            else if (strstr(name, "Wheel") || strstr(name, "Fit")) wheels += took;
        }
        printf("    %d cars %s: %.1f us a tick, beside %.1f us of their wheels\n", CARS, part == 0 ? "parked" : "driven", cars, wheels);
    }
    purr_world_free(&w);
}
#endif
