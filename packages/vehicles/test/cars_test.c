// Cars as Bullet's raycast vehicle has them (vehicles.purr): each goes where Godot 4.7.2's VehicleBody3D went, from the
// same start and told the same at the same steps, driven, steered, braked and sliding; it stands still where its brakes
// hold it; what's said of the whole car and of one wheel, whichever was said last; and what a car costs. Native and web
// pin the same hash.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cars.h"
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

// Godot's physics step
static const float DT = 1.0f / 60.0f;

#define CARS_HASH UINT64_C(0x9e2b99738921cd60)

static void start(purr_world *w, const Kind kind)
{
    b3t_check(true, true);
    b3t_forget();
    b3t_keep(true);
    purr_world_init(w, DT);
    w->Road.kind = kind;
    purr_world_tick(w); // Which makes the car; its steps are counted from the next tick on
}

static void steps(purr_world *w, const int count)
{
    for (int i = 0; i < count; i++) purr_world_tick(w);
}

static Box3D_Body car(purr_world *w)
{
    return purr_get_Box3D_Body(w, w->Road.car);
}

static purr_entity wheel_at(purr_world *w, const int index)
{
    return *(const purr_entity *)purr_list_at(w->Road.wheels, index, sizeof(purr_entity));
}

static Box3D_Wheel wheel(purr_world *w, const int index)
{
    return purr_get_Box3D_Wheel(w, wheel_at(w, index));
}

static float yaw(const purr_quaternion q)
{
    const purr_float4 v = q.value;
    return atan2f(2 * (v.w * v.y + v.x * v.z), 1 - 2 * (v.y * v.y + v.x * v.x));
}

// Where Godot 4.7.2 had the car after so many steps, how it was turned and how it went, and how far from there it may be.
// What Godot's car is told moves it a step later, and the package's at once: so Godot's is a step behind
typedef struct godot_car {
    Kind kind;
    int steps;
    float x, y, z, yaw, vx, vz;
    float within, within_yaw, within_velocity;
} godot_car;

static const godot_car godots[] = {
    {Kind_Drive, 120, 0, 0.7036f, 0, 0, 0, 0, 0.001f, 0.001f, 0.001f},
    {Kind_Drive, 300, 0, 0.7036f, 12.170f, 0, 0, 7.731f, 0.04f, 0.001f, 0.03f},
    {Kind_Drive, 600, 0, 0.7036f, 74.58f, 0, 0, 16.48f, 0.04f, 0.001f, 0.03f},
    {Kind_Steer, 360, 3.305f, 0.7035f, 18.211f, 0.774f, NAN, NAN, 0.25f, 0.015f, 0},
    {Kind_Steer, 420, 9.184f, 0.7035f, 19.976f, 1.497f, NAN, NAN, 0.25f, 0.015f, 0},
    {Kind_Steer, 600, 17.03f, 0.7035f, 9.48f, -3.072f, NAN, NAN, 0.25f, 0.015f, 0},
    {Kind_Brake, 360, 0, 0.7036f, 18.998f, 0, 0, 4.777f, 0.03f, 0.001f, 0.01f},
    {Kind_Brake, 390, 0, 0.7036f, 20.716f, 0, 0, 2.205f, 0.03f, 0.001f, 0.01f},
    {Kind_Brake, 480, 0, 0.7036f, 21.18f, 0, 0, 0, 0.03f, 0.001f, 0.001f},
    {Kind_Slide, 360, 9.048f, 0.7035f, 71.82f, 0.863f, 16.35f, 12.75f, 0.2f, 0.015f, 0.12f},
    {Kind_Slide, 420, 23.92f, 0.7035f, 72.16f, 2.279f, NAN, NAN, 0.2f, 0.015f, 0},
};

// For whoever compares a car with Godot's step by step: VEHICLES_KIND, the steps to go and how often to say
static bool printed(void)
{
    const char *only = getenv("VEHICLES_KIND"), *count = getenv("VEHICLES_STEPS"), *each = getenv("VEHICLES_EACH");
    if (!only || !count || !each) return false;
    purr_world w = {0};
    start(&w, (Kind)atoi(only));
    for (int i = 0; i <= atoi(count); i++) {
        const Box3D_Body b = car(&w);
        if (i % atoi(each) == 0) {
            printf("%d pos (%.4f, %.4f, %.4f) vel (%.4f, %.4f, %.4f) yaw %.4f av (%.3f, %.3f, %.3f)", i, (double)b.position.x, (double)b.position.y,
                   (double)b.position.z, (double)b.velocity.x, (double)b.velocity.y, (double)b.velocity.z, (double)yaw(b.rotation),
                   (double)b.angularVelocity.x, (double)b.angularVelocity.y, (double)b.angularVelocity.z);
            for (int k = 0; k < 4; k++) printf(" | %.0f %.3f", (double)wheel(&w, k).force * 60, (double)wheel(&w, k).forwardSlip);
            printf("\n");
        }
        steps(&w, 1);
    }
    purr_world_free(&w);
    return true;
}

PURR_TEST(vehicles_go_as_godots)
{
    if (printed()) return;
    purr_world w = {0};
    int at = 0;
    for (size_t i = 0; i < sizeof godots / sizeof godots[0]; i++) {
        const godot_car *g = &godots[i];
        if (i == 0 || g->kind != godots[i - 1].kind) {
            purr_world_free(&w);
            start(&w, g->kind);
            at = 0;
        }
        steps(&w, g->steps - 1 - at);
        at = g->steps - 1;
        const Box3D_Body b = car(&w);
        const float dx = b.position.x - g->x, dy = b.position.y - g->y, dz = b.position.z - g->z;
        const float off = sqrtf(dx * dx + dy * dy + dz * dz), turned = yaw(b.rotation);
        const float off_yaw = fabsf(turned - g->yaw);
        const float off_velocity = isnan(g->vx) ? 0 : fabsf(b.velocity.x - g->vx) + fabsf(b.velocity.z - g->vz);
        const bool same = off <= g->within && off_yaw <= g->within_yaw && off_velocity <= g->within_velocity;
        if (!same)
            printf("    car %d after %d steps: at (%.4f, %.4f, %.4f), %.4f m from Godot's; turned %.4f, %.4f off; velocity (%.4f, %.4f), %.4f off\n",
                   (int)g->kind, g->steps, (double)b.position.x, (double)b.position.y, (double)b.position.z, (double)off, (double)turned,
                   (double)off_yaw, (double)b.velocity.x, (double)b.velocity.z, (double)off_velocity);
        PURR_CHECK(same);
    }
    purr_world_free(&w);
}

// Let go of, a car stands still to the bit and sleeps, and what's said of it again wakes it; braked, it stays where it
// stopped, which Godot's creeps from
PURR_TEST(vehicles_stand)
{
    purr_world w = {0};
    start(&w, Kind_Own);
    steps(&w, 8);
    w.Road.kind = Kind_Many; // Which drives it, from step 120
    steps(&w, 111);
    PURR_CHECK(car(&w).asleep);
    const purr_float3 at = car(&w).position;
    steps(&w, 1);
    PURR_CHECK(car(&w).position.y == at.y && car(&w).position.x == at.x && wheel(&w, 0).grounded);
    steps(&w, 10);
    PURR_CHECK(!car(&w).asleep && car(&w).velocity.z > 0.1f);
    purr_world_free(&w);

    start(&w, Kind_Brake);
    steps(&w, 600);
    const purr_float3 stopped = car(&w).position;
    PURR_CHECK(car(&w).velocity.x == 0 && car(&w).velocity.z == 0);
    steps(&w, 300);
    PURR_CHECK(car(&w).position.z == stopped.z && car(&w).position.x == stopped.x);
    purr_world_free(&w);
}

// What was said last is what a wheel does: of it, or of the whole car. One that doesn't drive any more does what it did
// until it's told by itself, and one that drives again hears the car the next time something's said of it
PURR_TEST(vehicles_the_last_said)
{
    purr_world w = {0};
    start(&w, Kind_Own);
    static const struct {
        int steps;
        float left, right, brake; // Newtons of the rear wheels, and the left one's brake
    } said[] = {{10, 0, 0, 0}, {11, 100, 100, 0}, {21, 700, 100, 0}, {31, 700, 100, 0}, {41, 700, 300, 0}, {51, 700, 300, 0}, {61, 300, 300, 0},
                {71, 300, 300, 5}, {81, 300, 300, 0}, {91, 300, 300, 8}};
    int at = 0;
    for (size_t i = 0; i < sizeof said / sizeof said[0]; i++) {
        steps(&w, said[i].steps - at);
        at = said[i].steps;
        const float left = wheel(&w, 2).motorTorque / 0.4f, right = wheel(&w, 3).motorTorque / 0.4f, brake = wheel(&w, 2).brakeTorque / 0.4f * DT;
        const bool same = fabsf(left - said[i].left) < 0.01f && fabsf(right - said[i].right) < 0.01f && fabsf(brake - said[i].brake) < 0.01f;
        if (!same) printf("    after %d steps: %.1f and %.1f newtons, brake %.2f\n", at, (double)left, (double)right, (double)brake);
        PURR_CHECK(same);
        PURR_CHECK(wheel(&w, 0).motorTorque == 0); // A front wheel, which never drives
    }
    // Code that has the car in hand hears what it said of it itself, which the World doesn't have yet
    PURR_CHECK(w.Road.said.x == 0 && w.Road.said.y == 3 && w.Road.stands);
    PURR_CHECK(fabsf(w.Road.at.x - car(&w).position.x - 0.8f) < 0.02f && fabsf(w.Road.at.y - 0.4f) < 0.02f);
    purr_world_free(&w);
}

// The match set back to a snapshot plays the same, and every machine has these ticks
PURR_TEST(vehicles_replay)
{
    enum { TICKS = 480 };
    static uint64_t went[TICKS];
    purr_world w = {0}, saved = {0}, b = {0};
    start(&w, Kind_Slide);
    purr_world_copy(&saved, &w);
    uint64_t sequence = 0;
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
        sequence = purr_hash_more(sequence, &went[i], sizeof went[i]);
    }
    printf("    the car's %d ticks hash to %016llx\n", TICKS, (unsigned long long)sequence);
    PURR_CHECK(sequence == CARS_HASH);
    purr_world_copy(&b, &saved);
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&b);
        PURR_REQUIRE(purr_world_hash(&b) == went[i]);
    }
    purr_world_free(&b);
    purr_world_free(&saved);
    purr_world_free(&w);
}

#ifdef BOX3D_TEST_JOBS
// Sixty-four cars on the tick's threads: each tick's hash is one thread's
PURR_TEST(vehicles_on_threads)
{
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) return;
    purr_world a = {0}, b = {0};
    purr_world_init(&a, DT);
    purr_world_init(&b, DT);
    a.Road.kind = b.Road.kind = Kind_Many;
    a.Road.cars = b.Road.cars = 64;
    for (int i = 0; i < 360; i++) {
        purr_world_tick(&a);
        purr_world_tick_on(&b, jobs);
        PURR_REQUIRE(purr_world_hash(&a) == purr_world_hash(&b));
    }
    purr_world_free(&a);
    purr_world_free(&b);
}

// What a hundred cars cost in a tick on one thread, at rest and driven, by the systems of their wheels. Times are the
// machine's, so nothing's checked
PURR_TEST(vehicles_cost)
{
    enum { CARS = 100, TICKS = 25 };
    b3t_check(false, false); // Timed: as a match runs it
    b3t_forget();
    b3t_keep(true);
    purr_world w = {0}, kept = {0};
    purr_world_init(&w, DT);
    w.Road.kind = Kind_Many;
    w.Road.cars = CARS;
    static purr_profile profile;
    const purr_jobs alone = {.threads = 1, .profile = &profile};
    for (int part = 0; part < 2; part++) {
        while (w.Road.step < (part == 0 ? 90 : 180)) steps(&w, 1);
        purr_profile_clear(&profile);
        for (int i = 0; i < TICKS; i++) {
            purr_world_tick_on(&w, &alone);
            purr_world_copy(&kept, &w); // Kept and hashed as a match's is after every tick
            (void)purr_world_hash(&w);
        }
        double wheels = 0, fit = 0;
        for (uint32_t k = 0; k < profile.systems.count; k++) {
            const char *name = profile.systems.items[k].name;
            const double took = profile.systems.items[k].total * 1e3 / (TICKS);
            if (strstr(name, "Wheel")) wheels += took;
            if (strstr(name, "Fit")) fit += took;
            if (getenv("VEHICLES_SYSTEMS") && took > 1) printf("        %-24s %.2f us\n", name, took);
        }
        printf("    %d cars %s: their wheels %.1f us a tick, and fitting them %.1f us\n", CARS, part == 0 ? "at rest" : "driven", wheels, fit);
    }
    purr_world_free(&kept);
    purr_world_free(&w);
}
#endif
