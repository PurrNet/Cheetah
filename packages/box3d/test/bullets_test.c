// Two bodies that move fast and are both bullets (Continuous Dynamic) meet: each is swept against the others' motion
// (box3d/CHANGES.md, Bullets against bullets). Box3D's own skipped every bullet, so a spinning stick went through a
// ball that both had it on. On any number of threads a match of them is the same bits.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <box3d/box3d.h>
#include "purr_test.h"

#define DT (1.0f / 60.0f)

#ifdef __wasm__
// The bridge's, which the solver's workers sleep by on the web. There are none here: one thread steps.
bool b3t_stage_sleep(const uint32_t *bits, uint32_t seen);
void b3t_stage_wake(const uint32_t *bits);
bool b3t_stage_sleep(const uint32_t *bits, const uint32_t seen) { return (void)bits, (void)seen, false; }
void b3t_stage_wake(const uint32_t *bits) { (void)bits; }
#endif

#define CROWD_HASH UINT64_C(0x477cf448b3fc5fbd)

static b3WorldId world_of(const int workers)
{
    b3WorldDef def = b3DefaultWorldDef();
    def.gravity = (b3Vec3){0};
    def.enableSleep = false;
    def.workerCount = workers;
    return b3CreateWorld(&def);
}

static b3BodyId ball(const b3WorldId world, const b3Pos at, const b3Vec3 velocity, const float radius, const bool bullet)
{
    b3BodyDef def = b3DefaultBodyDef();
    def.type = b3_dynamicBody;
    def.position = at;
    def.linearVelocity = velocity;
    def.isBullet = bullet;
    const b3BodyId id = b3CreateBody(world, &def);
    b3ShapeDef shape = b3DefaultShapeDef();
    shape.density = 0.1f;
    const b3Sphere sphere = {{0}, radius};
    b3CreateSphereShape(id, &shape, &sphere);
    return id;
}

// A stick 2.6 long on either side of what holds it, heavy beside the ball
static b3BodyId stick(const b3WorldId world, const bool bullet)
{
    b3BodyDef def = b3DefaultBodyDef();
    def.type = b3_dynamicBody;
    def.isBullet = bullet;
    def.motionLocks = (b3MotionLocks){.linearX = true, .linearY = true, .linearZ = true};
    const b3BodyId id = b3CreateBody(world, &def);
    b3ShapeDef shape = b3DefaultShapeDef();
    shape.density = 100.0f;
    for (int side = -1; side <= 1; side += 2) {
        const b3BoxHull hull = b3MakeOffsetBoxHull(0.175f, 1.3f, 0.28f, (b3Vec3){.y = 1.5f * (float)side});
        b3CreateHullShape(id, &shape, &hull.base);
    }
    return id;
}

// How many of 50 swings, each a 50th of a tick's turn on, go through a ball that stands
static int swings_through(const float degrees, const bool stick_bullet, const bool ball_bullet)
{
    const float speed = degrees * 3.14159265f / 180.0f;
    int through = 0;
    for (int i = 0; i < 50; i++) {
        const b3WorldId world = world_of(1);
        const b3BodyId held = stick(world, stick_bullet);
        const float angle = 1.2f + (float)i / 50.0f * speed * DT, away = 1.6f + 0.02f * (float)(i * 37 % 50);
        const b3BodyId hit = ball(world, (b3Pos){.x = away * sinf(angle), .y = away * cosf(angle)}, (b3Vec3){0}, 0.3f, ball_bullet);
        for (int t = 0; t < (int)(2.2f / (speed * DT)); t++) {
            b3Body_SetAngularVelocity(held, (b3Vec3){0.0f, 0.0f, -speed});
            b3World_Step(world, DT, 4);
        }
        through += b3Length(b3Body_GetLinearVelocity(hit)) < 0.5f * speed * away;
        b3DestroyWorld(world);
    }
    return through;
}

// How many of 50 balls go through a stick that stands
static int shots_through(const float speed, const bool stick_bullet, const bool ball_bullet)
{
    int through = 0;
    for (int i = 0; i < 50; i++) {
        const b3WorldId world = world_of(1);
        stick(world, stick_bullet);
        const float along = 0.6f + 0.036f * (float)(i * 37 % 50), from = -3.0f - (float)i / 50.0f * speed * DT;
        const b3BodyId shot = ball(world, (b3Pos){.x = from, .y = along}, (b3Vec3){.x = speed}, 0.3f, ball_bullet);
        for (int t = 0; t < 30; t++) b3World_Step(world, DT, 4);
        through += b3Body_GetLinearVelocity(shot).x > 0.5f * speed;
        b3DestroyWorld(world);
    }
    return through;
}

PURR_TEST(box3d_a_spinning_stick_hits_a_ball_when_both_are_bullets)
{
    PURR_CHECK(swings_through(720.0f, true, true) == 0);
    PURR_CHECK(swings_through(1440.0f, true, true) == 0);
    PURR_CHECK(shots_through(40.0f, true, true) == 0);
    PURR_CHECK(swings_through(1440.0f, false, false) > 0); // ...which it doesn't when neither is
}

PURR_TEST(box3d_two_bullets_that_cross_in_one_tick_meet)
{
    for (int i = 0; i < 50; i++) {
        const b3WorldId world = world_of(1);
        const float off = (float)i / 50.0f * 3.0f;
        const b3BodyId a = ball(world, (b3Pos){.x = -6.0f + off}, (b3Vec3){.x = 100.0f}, 0.1f, true);
        const b3BodyId b = ball(world, (b3Pos){.x = 6.0f + off}, (b3Vec3){.x = -100.0f}, 0.1f, true);
        for (int t = 0; t < 12; t++) b3World_Step(world, DT, 4);
        PURR_CHECK(b3Body_GetPosition(a).x < b3Body_GetPosition(b).x);
        b3DestroyWorld(world);
    }
}

PURR_TEST(box3d_a_bullet_that_flies_beside_another_isnt_stopped)
{
    const b3WorldId world = world_of(1);
    b3BodyId flying[8];
    for (int i = 0; i < 8; i++) flying[i] = ball(world, (b3Pos){.x = 0.0f, .y = 0.3f * (float)i}, (b3Vec3){.x = 100.0f}, 0.1f, true);
    for (int t = 0; t < 60; t++) b3World_Step(world, DT, 4);
    for (int i = 0; i < 8; i++) PURR_CHECK(fabsf((float)b3Body_GetPosition(flying[i]).x - 100.0f) < 0.01f);
    b3DestroyWorld(world);
}

enum { MANY = 600, TICKS = 40 };

static float next(uint64_t *state)
{
    *state = *state * UINT64_C(6364136223846793005) + UINT64_C(1442695040888963407);
    return (float)(*state >> 40) / 8388608.0f - 1.0f;
}

static uint64_t crowd(const int workers)
{
    const b3WorldId world = world_of(workers);
    b3BodyId ids[MANY];
    uint64_t state = 7;
    for (int i = 0; i < MANY; i++) {
        const float x = next(&state) * 12.0f, y = next(&state) * 12.0f, u = next(&state) * 100.0f, v = next(&state) * 100.0f;
        ids[i] = ball(world, (b3Pos){.x = x, .y = y}, (b3Vec3){.x = u, .y = v}, 0.1f + 0.05f * (float)(i % 5), i % 7 != 0);
    }
    uint64_t hash = UINT64_C(14695981039346656037);
    for (int t = 0; t < TICKS; t++) {
        b3World_Step(world, DT, 4);
        for (int i = 0; i < MANY; i++) {
            const b3Pos p = b3Body_GetPosition(ids[i]);
            const b3Vec3 v = b3Body_GetLinearVelocity(ids[i]);
            const float seen[4] = {(float)p.x, (float)p.y, v.x, v.y};
            uint32_t bits[4];
            memcpy(bits, seen, sizeof bits);
            for (int k = 0; k < 4; k++) hash = (hash ^ bits[k]) * UINT64_C(1099511628211);
        }
    }
    b3DestroyWorld(world);
    return hash;
}

PURR_TEST(box3d_a_crowd_of_bullets_is_the_same_bits_on_any_threads)
{
    const uint64_t one = crowd(1);
    if (one != CROWD_HASH) printf("the crowd: 0x%016llx\n", (unsigned long long)one);
    PURR_CHECK(one == CROWD_HASH); // Native and web
#ifdef BULLETS_THREADS
    for (int again = 0; again < 5; again++) PURR_CHECK(crowd(8) == one);
#endif
}
