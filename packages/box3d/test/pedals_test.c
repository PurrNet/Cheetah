// Cars driven by their pedals (pedals.purr): one speeds up as its settings say, goes no faster than its top speed, brakes
// as they say and stays where it stopped; goes backward; brakes first where the pedal is against its way; steers right for
// right, less the faster it goes, and leans less with its antiRoll; slides its tail with the handbrake; sleeps; is driven
// by the wheels it says; is the same whichever way its wheels roll along its body; takes numbers that are none; and is the
// same from a snapshot. Native and web pin the same hash. And what a car costs beside its wheels.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pedals.h"
#include "purr/time.h"
#include "purr_test.h"

#ifdef BOX3D_TEST_JOBS
#include "purr/jobs.h"
#endif

// bridge.c
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
void b3t_keep(bool on);

#define PEDALS_HASH UINT64_C(0x2ebc7e7d4c3af86c)

static const float DT = 0.02f;

static void start(purr_world *w)
{
    b3t_check(true, true);
    b3t_forget();
    b3t_keep(true);
    purr_world_init(w, DT);
}

static void run(purr_world *w, const float seconds)
{
    const int count = (int)lroundf(seconds / DT);
    for (int i = 0; i < count; i++) purr_world_tick(w);
}

static Box3D_Body body(purr_world *w)
{
    return purr_get_Box3D_Body(w, w->Yard.car);
}

static Box3D_Car car(purr_world *w)
{
    return purr_get_Box3D_Car(w, w->Yard.car);
}

static Box3D_Wheel wheel(purr_world *w, const int index)
{
    return purr_get_Box3D_Wheel(w, *(const purr_entity *)purr_list_at(w->Yard.wheels, index, sizeof(purr_entity)));
}

// How far over the car leans, in degrees: how high its own right is
static float lean(purr_world *w)
{
    const purr_float4 q = body(w).rotation.value;
    return asinf(2 * (q.x * q.y + q.w * q.z)) * 57.29578f;
}

// Which way its nose points, in degrees to the right of ahead
static float heading(purr_world *w)
{
    const purr_float4 q = body(w).rotation.value;
    return atan2f(2 * (q.x * q.z + q.w * q.y), 1 - 2 * (q.x * q.x + q.y * q.y)) * 57.29578f;
}

PURR_TEST(box3d_pedals_speed_up_and_stop)
{
    purr_world w = {0};
    start(&w);
    run(&w, 1);
    const float from = body(&w).position.z;
    w.Yard.throttle = 1;
    run(&w, 2);
    const float after_two = car(&w).speed;
    run(&w, 28);
    const float top = car(&w).speed;
    w.Yard.throttle = 0;
    w.Yard.brake = 1;
    const float braked_at = body(&w).position.z;
    run(&w, 2);
    const float after_brakes = car(&w).speed;
    run(&w, 6);
    const Box3D_Body stopped = body(&w);
    run(&w, 3);
    printf("    %.2f m/s after 2 s, %.2f at most, %.2f after 2 s of brakes, stopped in %.1f m\n", (double)after_two, (double)top, (double)after_brakes,
           (double)(stopped.position.z - braked_at));
    PURR_CHECK(from < 0.1f && fabsf(after_two - 12) < 1); // 6 meters a second, each second
    PURR_CHECK(top > 39 && top < 40.01f);
    PURR_CHECK(fabsf(top - after_brakes - 18) < 2.5f); // 9 meters a second, each second
    PURR_CHECK(car(&w).speed == 0 && body(&w).position.z == stopped.position.z && body(&w).asleep);
    PURR_CHECK(fabsf(stopped.position.x) < 0.5f);
    purr_world_free(&w);
}

PURR_TEST(box3d_pedals_go_back)
{
    purr_world w = {0};
    start(&w);
    run(&w, 1);
    w.Yard.throttle = -1;
    run(&w, 6);
    printf("    %.2f m/s backward\n", (double)-car(&w).speed);
    PURR_CHECK(car(&w).speed < -9.5f && car(&w).speed > -10.3f);
    // Against its way it brakes, and then goes that way
    w.Yard.throttle = 1;
    purr_world_tick(&w);
    PURR_CHECK(wheel(&w, 2).motorTorque == 0 && wheel(&w, 0).brakeTorque > 0);
    run(&w, 4);
    PURR_CHECK(car(&w).speed > 5 && wheel(&w, 0).brakeTorque == 0);
    purr_world_free(&w);
}

// How far to the right it's turned after 3 s of the wheel at 1, from `speed` on, and how far it leaned at most
static float turned(purr_world *w, const CarLike like, const float seconds, float *leaned)
{
    start(w);
    w->Yard.like = like;
    run(w, 1);
    w->Yard.throttle = 1;
    run(w, seconds);
    w->Yard.throttle = 0.2f;
    w->Yard.steer = 1;
    float before = heading(w), way = 0;
    for (int i = 0; i < 100; i++) {
        purr_world_tick(w);
        const float now = heading(w);
        way += remainderf(now - before, 360);
        before = now;
        if (leaned && fabsf(lean(w)) > *leaned) *leaned = fabsf(lean(w));
    }
    return way;
}

static CarLike usual(void)
{
    purr_world w = {0};
    purr_world_init(&w, DT);
    const CarLike like = w.Yard.like;
    purr_world_free(&w);
    return like;
}

PURR_TEST(box3d_pedals_steer)
{
    purr_world w = {0};
    CarLike like = usual();
    float stiff = 0, loose = 0;
    const float right = turned(&w, like, 2, &stiff);
    PURR_CHECK(body(&w).position.x > 1); // Its right is +x
    PURR_CHECK(wheel(&w, 0).steerAngle > 0 && wheel(&w, 2).steerAngle == 0);
    const float slow = car(&w).steered, slow_by = car(&w).speed;
    purr_world_free(&w);
    like.antiRoll = 0;
    (void)turned(&w, like, 2, &loose);
    purr_world_free(&w);
    like = usual();
    (void)turned(&w, like, 12, NULL);
    const float fast = car(&w).steered, fast_by = car(&w).speed;
    const float upright = fabsf(lean(&w));
    purr_world_free(&w);
    printf("    %.0f degrees to the right in 2 s, leaning %.2f degrees, %.2f with springs alone; its wheels at %.1f degrees, and at %.1f after more speed\n",
           (double)right, (double)stiff, (double)loose, (double)slow, (double)fast);
    PURR_CHECK(right > 30);
    PURR_CHECK(stiff < loose * 0.8f);
    // 35 degrees standing and 8 at 40 meters a second
    PURR_CHECK(fast < slow && fabsf(slow - (35 - 27 * slow_by / 40)) < 1 && fabsf(fast - (35 - 27 * fast_by / 40)) < 1);
    PURR_CHECK(upright < 10);
}

PURR_TEST(box3d_pedals_handbrake)
{
    // The same turn with the handbrake pulled brings its tail round further
    float ways[2];
    for (int pulled = 0; pulled < 2; pulled++) {
        purr_world w = {0};
        start(&w);
        run(&w, 1);
        w.Yard.throttle = 1;
        run(&w, 3);
        w.Yard.throttle = 0;
        w.Yard.steer = 1;
        w.Yard.handbrake = pulled == 1;
        run(&w, 1);
        const purr_float3 v = body(&w).velocity;
        ways[pulled] = fabsf(remainderf(heading(&w) - atan2f(v.x, v.z) * 57.29578f, 360));
        if (pulled) PURR_CHECK(wheel(&w, 2).brakeTorque > 10 * wheel(&w, 0).brakeTorque && fabsf(wheel(&w, 2).spin) < 1);
        purr_world_free(&w);
    }
    printf("    it slides %.1f degrees off its way, %.1f with the handbrake\n", (double)ways[0], (double)ways[1]);
    PURR_CHECK(ways[1] > ways[0] + 5);
}

PURR_TEST(box3d_pedals_drive)
{
    for (int drive = 0; drive < 3; drive++) {
        purr_world w = {0};
        start(&w);
        w.Yard.like.drive = (Box3D_CarDrive)drive;
        run(&w, 1);
        w.Yard.throttle = 1;
        run(&w, 2);
        const bool front = wheel(&w, 0).motorTorque > 0, rear = wheel(&w, 2).motorTorque > 0;
        PURR_CHECK(front == (drive != Box3D_CarDrive_Rear) && rear == (drive != Box3D_CarDrive_Front));
        // Two wheels hold less than the 6 meters a second it asks for each second, and four all of it
        printf("    %.2f m/s after 2 s, driven by %s\n", (double)car(&w).speed, drive == Box3D_CarDrive_All ? "all" : front ? "its front" : "its rear");
        PURR_CHECK(car(&w).speed > (drive == Box3D_CarDrive_All ? 11.5f : 8) && car(&w).speed < 12.1f);
        purr_world_free(&w);
    }
}

PURR_TEST(box3d_pedals_rest)
{
    // Left alone it sleeps, on a slope too, and with its wheels held turned
    for (int kind = 0; kind < 3; kind++) {
        purr_world w = {0};
        start(&w);
        w.Yard.slope = kind == 1 ? 10 : 0;
        w.Yard.steer = kind == 2 ? 1 : 0;
        run(&w, 4);
        PURR_CHECK(body(&w).asleep);
        const float at = body(&w).position.z;
        run(&w, 2);
        PURR_CHECK(body(&w).position.z == at);
        w.Yard.throttle = 1;
        run(&w, 1);
        PURR_CHECK(!body(&w).asleep && car(&w).speed > 3);
        purr_world_free(&w);
    }
}

PURR_TEST(box3d_pedals_either_way)
{
    // Wheels that roll along the body's -z: its front is there, and it goes there
    purr_world w = {0};
    start(&w);
    w.Yard.backward = true;
    run(&w, 1);
    w.Yard.throttle = 1;
    w.Yard.steer = 1;
    run(&w, 1);
    PURR_CHECK(car(&w).speed > 3 && body(&w).position.z < -1 && body(&w).position.x < 0);
    PURR_CHECK(wheel(&w, 0).steerAngle > 0 && wheel(&w, 2).steerAngle == 0 && wheel(&w, 2).motorTorque > 0);
    purr_world_free(&w);

    // Where +x is the left of a car that faces +z, its right is -x
    start(&w);
    w.Yard.rightHanded = true;
    run(&w, 1);
    w.Yard.throttle = 1;
    w.Yard.steer = 1;
    run(&w, 1);
    PURR_CHECK(body(&w).position.z > 1 && body(&w).position.x < -0.2f && wheel(&w, 0).steerAngle < 0);
    purr_world_free(&w);
}

// What a car does as it's driven, in meters: how fast after 2 s of gas and after 30, how hard its wheels press then in
// newtons, how fast after 2 s of coasting, and how far right it went for a second's turn
typedef struct drive {
    float after_two, top, pressed, coasts, right;
    bool sleeps;
} drive;

static drive driven(const bool centimeters)
{
    const float meter = centimeters ? 100.0f : 1.0f;
    purr_world w = {0};
    drive d = {0};
    start(&w);
    w.Yard.centimeters = centimeters;
    run(&w, 1);
    w.Yard.throttle = 1;
    run(&w, 2);
    d.after_two = car(&w).speed / meter;
    run(&w, 28);
    d.top = car(&w).speed / meter;
    for (int i = 0; i < 4; i++) d.pressed += wheel(&w, i).force / meter;
    w.Yard.throttle = 0;
    run(&w, 2);
    d.coasts = car(&w).speed / meter;
    w.Yard.steer = 1;
    const Box3D_Body from = body(&w);
    run(&w, 1);
    d.right = (centimeters ? body(&w).position.y - from.position.y : body(&w).position.x - from.position.x) / meter;
    w.Yard.steer = 0;
    w.Yard.brake = 1;
    run(&w, 10);
    w.Yard.brake = 0;
    run(&w, 3);
    d.sleeps = body(&w).asleep;
    purr_world_free(&w);
    return d;
}

PURR_TEST(box3d_pedals_in_centimeters)
{
    const drive meters = driven(false), unreal = driven(true);
    const drive *const both[] = {&meters, &unreal};
    for (int i = 0; i < 2; i++)
        printf("    in %s: %.2f m/s after 2 s, %.2f at most, pressed with %.0f N, %.2f after 2 s with no foot on it, %.2f m to the right%s\n", i ? "centimeters" : "meters",
               (double)both[i]->after_two, (double)both[i]->top, (double)both[i]->pressed, (double)both[i]->coasts, (double)both[i]->right, both[i]->sleeps ? ", sleeps" : "");
    PURR_CHECK(fabsf(meters.after_two - unreal.after_two) < 0.2f && fabsf(meters.top - unreal.top) < 0.2f);
    PURR_CHECK(meters.pressed > 1500 * 9.81f * 1.25f && fabsf(meters.pressed - unreal.pressed) < 500); // Downforce is down, whichever way that is
    PURR_CHECK(meters.top - meters.coasts > 0.5f && fabsf(meters.coasts - unreal.coasts) < 0.2f);
    PURR_CHECK(meters.right > 1 && fabsf(meters.right - unreal.right) < 0.5f);
    PURR_CHECK(meters.sleeps && unreal.sleeps);
}

PURR_TEST(box3d_pedals_bad_numbers)
{
    const float bad[] = {NAN, INFINITY, -INFINITY, 1e38f, -1e38f};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
        for (int field = 0; field < 12; field++) {
            purr_world w = {0};
            start(&w);
            float *const settings[] = {&w.Yard.like.topSpeed, &w.Yard.like.reverseSpeed, &w.Yard.like.acceleration, &w.Yard.like.brakeForce,
                                       &w.Yard.like.steerAngle, &w.Yard.like.steerAngleAtTopSpeed, &w.Yard.like.steerSpeed, &w.Yard.like.antiRoll,
                                       &w.Yard.like.downforce, &w.Yard.throttle, &w.Yard.steer, &w.Yard.brake};
            w.Yard.throttle = 1;
            w.Yard.steer = 0.5f;
            *settings[field] = bad[i];
            run(&w, 2);
            const Box3D_Body b = body(&w);
            const bool ok = isfinite(b.position.x) && isfinite(b.position.y) && isfinite(b.position.z) && isfinite(b.velocity.x) && isfinite(car(&w).speed)
                            && isfinite(car(&w).steered);
            if (!ok) printf("    setting %d at %g\n", field, (double)bad[i]);
            PURR_CHECK(ok);
            purr_world_free(&w);
        }
}

PURR_TEST(box3d_pedals_snapshot_replay)
{
    enum { TICKS = 200, FROM = 60 };
    purr_world w = {0}, kept = {0};
    start(&w);
    uint64_t hashes[TICKS], all = 0;
    for (int i = 0; i < TICKS; i++) {
        if (i == FROM) purr_world_copy(&kept, &w);
        w.Yard.throttle = i > 30 && i < 150 ? 1 : 0;
        w.Yard.steer = i > 80 ? -0.6f : 0;
        w.Yard.handbrake = i > 160;
        purr_world_tick(&w);
        hashes[i] = purr_world_hash(&w);
        all = all * 1099511628211u ^ hashes[i];
    }
    purr_world_copy(&w, &kept);
    int apart = 0;
    for (int i = FROM; i < TICKS; i++) {
        w.Yard.throttle = i > 30 && i < 150 ? 1 : 0;
        w.Yard.steer = i > 80 ? -0.6f : 0;
        w.Yard.handbrake = i > 160;
        purr_world_tick(&w);
        apart += purr_world_hash(&w) != hashes[i];
    }
    PURR_CHECK(apart == 0);
    if (all != PEDALS_HASH) printf("    the hash is 0x%016llx\n", (unsigned long long)all);
    PURR_CHECK(all == PEDALS_HASH);
    purr_world_free(&kept);
    purr_world_free(&w);
}

#ifdef BOX3D_TEST_JOBS
PURR_TEST(box3d_pedals_cost)
{
    b3t_check(false, false); // Timed: as a match runs it
    b3t_forget();
    b3t_keep(true);
    purr_world w = {0};
    purr_world_init(&w, DT);
    w.Yard.cars = 100;
    static purr_profile profile;
    const purr_jobs alone = {.threads = 1, .profile = &profile};
    for (int part = 0; part < 2; part++) {
        w.Yard.throttle = part == 0 ? 0 : 1;
        w.Yard.steer = part == 0 ? 0 : 0.2f;
        run(&w, 3);
        purr_profile_clear(&profile);
        for (int i = 0; i < 100; i++) purr_world_tick_on(&w, &alone);
        double cars = 0, wheels = 0;
        for (uint32_t k = 0; k < profile.systems.count; k++) {
            const char *name = profile.systems.items[k].name;
            if (strstr(name, "DriveCars")) cars += profile.systems.items[k].total * 1e3 / 100;
            else if (strstr(name, "Wheel")) wheels += profile.systems.items[k].total * 1e3 / 100;
        }
        printf("    100 cars %s: %.1f us, beside %.1f us of their wheels\n", part == 0 ? "asleep" : "driven", cars, wheels);
    }
    purr_world_free(&w);
}
#endif
