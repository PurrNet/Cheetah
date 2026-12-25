// Two bodies that move fast and are both bullets (Continuous Dynamic) meet: each is swept against the others' motion
// (box2d/CHANGES.md, Bullets against bullets). Box2D's own skipped every bullet, so a spinning stick went through a
// ball that both had it on. On any number of threads a match of them is the same bits.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <box2d/box2d.h>
#include "purr_test.h"

#define DT (1.0f / 60.0f)

#ifdef __wasm__
// The bridge's, which the solver's workers sleep by on the web. There are none here: one thread steps.
bool b2t_stage_sleep(const uint32_t *bits, uint32_t seen);
void b2t_stage_wake(const uint32_t *bits);
bool b2t_stage_sleep(const uint32_t *bits, const uint32_t seen) { return (void)bits, (void)seen, false; }
void b2t_stage_wake(const uint32_t *bits) { (void)bits; }
#endif

#define CROWD_HASH UINT64_C(0x66e09df38bd3ea04)

static b2WorldId world_of(const int workers)
{
    b2WorldDef def = b2DefaultWorldDef();
    def.gravity = (b2Vec2){0};
    def.enableSleep = false;
    def.workerCount = workers;
    return b2CreateWorld(&def);
}

static b2BodyId ball(const b2WorldId world, const b2Pos at, const b2Vec2 velocity, const float radius, const bool bullet)
{
    b2BodyDef def = b2DefaultBodyDef();
    def.type = b2_dynamicBody;
    def.position = at;
    def.linearVelocity = velocity;
    def.isBullet = bullet;
    const b2BodyId id = b2CreateBody(world, &def);
    b2ShapeDef shape = b2DefaultShapeDef();
    shape.density = 0.1f;
    const b2Circle circle = {{0}, radius};
    b2CreateCircleShape(id, &shape, &circle);
    return id;
}

// A stick 2.6 long on either side of what holds it, heavy beside the ball
static b2BodyId stick(const b2WorldId world, const bool bullet)
{
    b2BodyDef def = b2DefaultBodyDef();
    def.type = b2_dynamicBody;
    def.isBullet = bullet;
    def.motionLocks = (b2MotionLocks){.linearX = true, .linearY = true};
    const b2BodyId id = b2CreateBody(world, &def);
    b2ShapeDef shape = b2DefaultShapeDef();
    shape.density = 100.0f;
    for (int side = -1; side <= 1; side += 2) {
        const b2Polygon box = b2MakeOffsetBox(0.175f, 1.3f, (b2Vec2){.y = 1.5f * (float)side}, b2Rot_identity);
        b2CreatePolygonShape(id, &shape, &box);
    }
    return id;
}

// How many of 50 swings, each a 50th of a tick's turn on, go through a ball that stands
static int swings_through(const float degrees, const bool stick_bullet, const bool ball_bullet)
{
    const float speed = degrees * 3.14159265f / 180.0f;
    int through = 0;
    for (int i = 0; i < 50; i++) {
        const b2WorldId world = world_of(1);
        const b2BodyId held = stick(world, stick_bullet);
        const float angle = 1.2f + (float)i / 50.0f * speed * DT, away = 1.6f + 0.02f * (float)(i * 37 % 50);
        const b2BodyId hit = ball(world, (b2Pos){.x = away * sinf(angle), .y = away * cosf(angle)}, (b2Vec2){0}, 0.3f, ball_bullet);
        for (int t = 0; t < (int)(2.2f / (speed * DT)); t++) {
            b2Body_SetAngularVelocity(held, -speed);
            b2World_Step(world, DT, 4);
        }
        through += b2Length(b2Body_GetLinearVelocity(hit)) < 0.5f * speed * away;
        b2DestroyWorld(world);
    }
    return through;
}

// How many of 50 balls go through a stick that stands
static int shots_through(const float speed, const bool stick_bullet, const bool ball_bullet)
{
    int through = 0;
    for (int i = 0; i < 50; i++) {
        const b2WorldId world = world_of(1);
        stick(world, stick_bullet);
        const float along = 0.6f + 0.036f * (float)(i * 37 % 50), from = -3.0f - (float)i / 50.0f * speed * DT;
        const b2BodyId shot = ball(world, (b2Pos){.x = from, .y = along}, (b2Vec2){.x = speed}, 0.3f, ball_bullet);
        for (int t = 0; t < 30; t++) b2World_Step(world, DT, 4);
        through += b2Body_GetLinearVelocity(shot).x > 0.5f * speed;
        b2DestroyWorld(world);
    }
    return through;
}

PURR_TEST(box2d_a_spinning_stick_hits_a_ball_when_both_are_bullets)
{
    PURR_CHECK(swings_through(720.0f, true, true) == 0);
    PURR_CHECK(swings_through(1440.0f, true, true) == 0);
    PURR_CHECK(shots_through(40.0f, true, true) == 0);
    PURR_CHECK(swings_through(1440.0f, false, false) > 0); // ...which it doesn't when neither is
}

PURR_TEST(box2d_two_bullets_that_cross_in_one_tick_meet)
{
    for (int i = 0; i < 50; i++) {
        const b2WorldId world = world_of(1);
        const float off = (float)i / 50.0f * 3.0f;
        const b2BodyId a = ball(world, (b2Pos){.x = -6.0f + off}, (b2Vec2){.x = 100.0f}, 0.1f, true);
        const b2BodyId b = ball(world, (b2Pos){.x = 6.0f + off}, (b2Vec2){.x = -100.0f}, 0.1f, true);
        for (int t = 0; t < 12; t++) b2World_Step(world, DT, 4);
        PURR_CHECK(b2Body_GetPosition(a).x < b2Body_GetPosition(b).x);
        b2DestroyWorld(world);
    }
}

PURR_TEST(box2d_a_bullet_that_flies_beside_another_isnt_stopped)
{
    const b2WorldId world = world_of(1);
    b2BodyId flying[8];
    for (int i = 0; i < 8; i++) flying[i] = ball(world, (b2Pos){.x = 0.0f, .y = 0.3f * (float)i}, (b2Vec2){.x = 100.0f}, 0.1f, true);
    for (int t = 0; t < 60; t++) b2World_Step(world, DT, 4);
    for (int i = 0; i < 8; i++) PURR_CHECK(fabsf((float)b2Body_GetPosition(flying[i]).x - 100.0f) < 0.01f);
    b2DestroyWorld(world);
}

enum { MANY = 600, TICKS = 40 };

static float next(uint64_t *state)
{
    *state = *state * UINT64_C(6364136223846793005) + UINT64_C(1442695040888963407);
    return (float)(*state >> 40) / 8388608.0f - 1.0f;
}

static uint64_t crowd(const int workers)
{
    const b2WorldId world = world_of(workers);
    b2BodyId ids[MANY];
    uint64_t state = 7;
    for (int i = 0; i < MANY; i++) {
        const float x = next(&state) * 12.0f, y = next(&state) * 12.0f, u = next(&state) * 100.0f, v = next(&state) * 100.0f;
        ids[i] = ball(world, (b2Pos){.x = x, .y = y}, (b2Vec2){.x = u, .y = v}, 0.1f + 0.05f * (float)(i % 5), i % 7 != 0);
    }
    uint64_t hash = UINT64_C(14695981039346656037);
    for (int t = 0; t < TICKS; t++) {
        b2World_Step(world, DT, 4);
        for (int i = 0; i < MANY; i++) {
            const b2Pos p = b2Body_GetPosition(ids[i]);
            const b2Vec2 v = b2Body_GetLinearVelocity(ids[i]);
            const float seen[4] = {(float)p.x, (float)p.y, v.x, v.y};
            uint32_t bits[4];
            memcpy(bits, seen, sizeof bits);
            for (int k = 0; k < 4; k++) hash = (hash ^ bits[k]) * UINT64_C(1099511628211);
        }
    }
    b2DestroyWorld(world);
    return hash;
}

PURR_TEST(box2d_a_crowd_of_bullets_is_the_same_bits_on_any_threads)
{
    const uint64_t one = crowd(1);
    if (one != CROWD_HASH) printf("the crowd: 0x%016llx\n", (unsigned long long)one);
    PURR_CHECK(one == CROWD_HASH); // Native and web
#ifdef BULLETS_THREADS
    for (int again = 0; again < 5; again++) PURR_CHECK(crowd(8) == one);
#endif
}
