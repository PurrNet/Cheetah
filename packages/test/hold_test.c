#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "purr_test.h"

// Which bodies b2World_HoldBodies and b3World_HoldBodies hold for a client's
// predicted ticks, on Box2D and Box3D alone: what's far, whatever it touches,
// but what a body that isn't held moves. Compiled against each (HOLD_2D).

#if HOLD_2D
#include "box2d/box2d.h"
#define B(name) b2##name
#define TEST(name) PURR_TEST(box2d_##name)
#define VEC(x, y) ((b2Vec2){x, y})
#define ROUND(at, def) b2CreateCircleShape(at, &(def), &(b2Circle){{0, 0}, 0.5f})
#else
#include "box3d/box3d.h"
#define B(name) b3##name
#define TEST(name) PURR_TEST(box3d_##name)
#define VEC(x, y) ((b3Vec3){x, y, 0})
#define ROUND(at, def) b3CreateSphereShape(at, &(def), &(b3Sphere){{0, 0, 0}, 0.5f})
#endif

#ifdef __wasm__
// The bridge's, which the solver's workers sleep by on the web. There are none here: one thread steps.
#if HOLD_2D
#define STAGE(name) b2t_stage_##name
#else
#define STAGE(name) b3t_stage_##name
#endif
bool STAGE(sleep)(const uint32_t *bits, uint32_t seen);
void STAGE(wake)(const uint32_t *bits);
bool STAGE(sleep)(const uint32_t *bits, const uint32_t seen) { return (void)bits, (void)seen, false; }
void STAGE(wake)(const uint32_t *bits) { (void)bits; }
#endif

static B(WorldId) world_new(void)
{
    B(WorldDef) def = B(DefaultWorldDef)();
    def.gravity = VEC(0, 0);
    return B(CreateWorld)(&def);
}

// A ball half a meter round, which nothing slows
static B(BodyId) ball(const B(WorldId) world, const float x, const float y, const float speed)
{
    B(BodyDef) def = B(DefaultBodyDef)();
    def.type = B(_dynamicBody);
    def.position.x = x;
    def.position.y = y;
    def.linearVelocity = VEC(speed, 0);
    const B(BodyId) id = B(CreateBody)(world, &def);
    B(ShapeDef) shape = B(DefaultShapeDef)();
    ROUND(id, shape);
    return id;
}

static float x_of(const B(BodyId) id)
{
    return (float)B(Body_GetPosition)(id).x;
}

static void steps(const B(WorldId) world, const int count)
{
    for (int i = 0; i < count; i++) B(World_Step)(world, 1.0f / 60.0f, 4);
}

static void join(const B(WorldId) world, const B(BodyId) a, const B(BodyId) b)
{
    B(DistanceJointDef) def = B(DefaultDistanceJointDef)();
    def.base.bodyIdA = a;
    def.base.bodyIdB = b;
    def.length = 1.5f;
    B(CreateDistanceJoint)(world, &def);
}

// Bodies that met and parted are one island until it's split, which waits until one is to fall asleep. They're held as
// they are.
TEST(bodies_that_just_parted_are_held)
{
    const B(WorldId) world = world_new();
    const B(BodyId) far[2] = {ball(world, 0, 0, 6), ball(world, 1.5f, 0, -6)};
    steps(world, 15);
    B(Body_SetLinearVelocity)(far[0], VEC(-2, 0));
    B(Body_SetLinearVelocity)(far[1], VEC(2, 0));
    steps(world, 15);
    PURR_CHECK(fabsf(x_of(far[1]) - x_of(far[0])) > 1.1f);
    B(World_HoldBodies)(world, far, 2);
    PURR_CHECK(B(World_IsHolding)(world));
    PURR_CHECK(B(World_GetAwakeBodyCount)(world) == 0);
    B(DestroyWorld)(world);
}

// One body in the middle of a long row that touches is near: a few beside it stay awake, not the row.
TEST(a_near_body_keeps_a_few_of_a_pile_awake)
{
    enum { ROW = 1000 };
    const B(WorldId) world = world_new();
    B(BodyId) row[ROW], far[ROW];
    int count = 0;
    for (int i = 0; i < ROW; i++) {
        row[i] = ball(world, (float)i * 0.995f, 0, 0);
        if (i != ROW / 2) far[count++] = row[i];
    }
    steps(world, 1);
    PURR_REQUIRE(B(World_GetAwakeBodyCount)(world) == ROW);
    B(World_HoldBodies)(world, far, count);
    const int awake = B(World_GetAwakeBodyCount)(world);
    PURR_CHECK(awake >= 3 && awake <= 80);
    PURR_CHECK(B(Body_IsAwake)(row[ROW / 2 - 1]) && B(Body_IsAwake)(row[ROW / 2]) && B(Body_IsAwake)(row[ROW / 2 + 1]));
    PURR_CHECK(!B(Body_IsAwake)(row[0]) && !B(Body_IsAwake)(row[ROW - 1]));
    const float first = x_of(row[0]), last = x_of(row[ROW - 1]);
    steps(world, 20);
    PURR_CHECK(x_of(row[0]) == first && x_of(row[ROW - 1]) == last);
    PURR_CHECK(B(World_GetAwakeBodyCount)(world) == awake); // The held ones they touch don't wake
    B(DestroyWorld)(world);
}

// A far body that a near one pushes gives way, as in the confirmed tick.
TEST(what_a_near_body_pushes_moves)
{
    const B(WorldId) world = world_new();
    const B(BodyId) near = ball(world, 0, 0, 0), crate = ball(world, 0.995f, 0, 0), other = ball(world, 20, 0, 0);
    steps(world, 1);
    const B(BodyId) far[2] = {crate, other};
    B(World_HoldBodies)(world, far, 2);
    PURR_CHECK(B(World_GetAwakeBodyCount)(world) == 2);
    const float from = x_of(crate);
    for (int i = 0; i < 20; i++) {
        B(Body_SetLinearVelocity)(near, VEC(3, 0));
        steps(world, 1);
    }
    PURR_CHECK(x_of(crate) - from > 0.5f);
    PURR_CHECK(x_of(other) == 20.0f);
    B(DestroyWorld)(world);
}

// What's joined to a near body moves with it whole, however long the chain is, and one with nothing near is held.
TEST(what_is_joined_is_held_whole_or_not)
{
    enum { LINKS = 300 };
    const B(WorldId) world = world_new();
    B(BodyId) far[2 * LINKS];
    int count = 0;
    B(BodyId) before[2] = {0};
    for (int chain = 0; chain < 2; chain++) {
        for (int i = 0; i < LINKS; i++) {
            const B(BodyId) link = ball(world, (float)i * 1.5f, (float)chain * 5.0f, 0);
            if (i > 0) join(world, before[chain], link);
            before[chain] = link;
            if (chain == 1 || i > 0) far[count++] = link;
        }
    }
    steps(world, 1);
    B(World_HoldBodies)(world, far, count);
    PURR_CHECK(B(World_GetAwakeBodyCount)(world) == LINKS);
    PURR_CHECK(B(Body_IsAwake)(before[0]) && !B(Body_IsAwake)(before[1]));
    B(DestroyWorld)(world);
}

// A held body that's woken while near ones touch it moves with them from there on, and is held again if it's still far.
TEST(a_held_body_that_wakes_is_between_what_touches_it)
{
    const B(WorldId) world = world_new();
    B(BodyId) near[8];
    const B(BodyId) far[3] = {ball(world, 0, 0, 0), ball(world, 0.995f, 0, 0), ball(world, 30, 0, 0)};
    for (int i = 0; i < 8; i++) near[i] = ball(world, (float)i - 10.0f, 3.0f * (float)(i % 2 ? 1 : -1), 0);
    steps(world, 1);
    B(World_HoldBodies)(world, far, 3);
    PURR_CHECK(B(World_GetAwakeBodyCount)(world) == 8);
    const float at[3] = {x_of(far[0]), x_of(far[1]), x_of(far[2])};
    // One presses on each of two held ones that touch, and others touch each other meanwhile
#if HOLD_2D
    b2Body_SetTransform(near[0], (b2Pos){-1.1f, 0}, b2MakeRot(0));
    b2Body_SetTransform(near[1], (b2Pos){2.1f, 0}, b2MakeRot(0));
#else
    b3Body_SetTransform(near[0], (b3Pos){-1.1f, 0, 0}, b3Quat_identity);
    b3Body_SetTransform(near[1], (b3Pos){2.1f, 0, 0}, b3Quat_identity);
#endif
    for (int i = 0; i < 20; i++) {
        B(Body_SetLinearVelocity)(near[0], VEC(1, 0));
        B(Body_SetLinearVelocity)(near[1], VEC(-1, 0));
        steps(world, 1);
    }
    PURR_CHECK(x_of(far[0]) == at[0] && x_of(far[1]) == at[1] && x_of(near[0]) < -0.99f && x_of(near[1]) > 1.98f);
    PURR_CHECK(B(World_IsHolding)(world));

    B(Body_SetAwake)(far[0], true);
    PURR_CHECK(!B(World_IsHolding)(world)); // To be held again, or to move
    PURR_CHECK(B(World_GetAwakeBodyCount)(world) == 10);
    for (int i = 0; i < 40; i++) {
        B(Body_SetLinearVelocity)(near[0], VEC(3, 0));
        B(Body_SetLinearVelocity)(near[1], VEC(3, 0));
        steps(world, 1);
    }
    PURR_CHECK(x_of(far[0]) > 0.5f && x_of(far[1]) > x_of(far[0]) + 0.9f && x_of(near[0]) < x_of(far[0]) - 0.9f);
    PURR_CHECK(x_of(far[2]) == at[2]);

    B(World_HoldBodies)(world, far, 3);
    PURR_CHECK(B(World_IsHolding)(world));
    PURR_CHECK(!B(Body_IsAwake)(far[2]));
    B(DestroyWorld)(world);
}

// Near bodies that leave a held one at once, as one that's put elsewhere does, or slowly: it stays asleep where it is.
TEST(a_held_body_sleeps_on_when_near_ones_leave_it)
{
    const B(WorldId) world = world_new();
    const B(BodyId) far[1] = {ball(world, 0, 0, 0)};
    const B(BodyId) near[2] = {ball(world, -1.3f, 0, 1), ball(world, 1.3f, 0, -1)};
    steps(world, 1);
    B(World_HoldBodies)(world, far, 1);
    PURR_CHECK(B(World_GetAwakeBodyCount)(world) == 2);
    for (int i = 0; i < 30; i++) {
        B(Body_SetLinearVelocity)(near[0], VEC(1, 0));
        B(Body_SetLinearVelocity)(near[1], VEC(-1, 0));
        steps(world, 1);
    }
    PURR_CHECK(x_of(near[0]) > -1.02f && x_of(near[1]) < 1.02f); // Both touch it
#if HOLD_2D
    b2Body_SetTransform(near[0], (b2Pos){0, 20}, b2MakeRot(0));
    b2Body_SetTransform(near[1], (b2Pos){1.05f, 0}, b2MakeRot(0));
#else
    b3Body_SetTransform(near[0], (b3Pos){0, 20, 0}, b3Quat_identity);
    b3Body_SetTransform(near[1], (b3Pos){1.05f, 0, 0}, b3Quat_identity);
#endif
    B(Body_SetLinearVelocity)(near[1], VEC(1, 0));
    steps(world, 1);
    PURR_CHECK(!B(Body_IsAwake)(far[0]) && x_of(far[0]) == 0.0f);
    PURR_CHECK(B(World_IsHolding)(world));
    B(DestroyWorld)(world);
}

// A far body joined to a near one that isn't dynamic is held, and the joint with it. Once it wakes the two are one again:
// it goes where the near one goes, also after both came to rest.
TEST(a_held_body_that_wakes_goes_with_what_it_is_joined_to)
{
    const B(WorldId) world = world_new();
    const B(BodyId) lift = ball(world, 0, 0, 0), far[2] = {ball(world, 1.5f, 0, 0), ball(world, 30, 0, 0)};
    B(Body_SetType)(lift, B(_kinematicBody));
    join(world, lift, far[0]);
    steps(world, 1);
    B(World_HoldBodies)(world, far, 2);
    PURR_CHECK(B(World_GetAwakeBodyCount)(world) == 1);
    B(Body_SetAwake)(far[0], true);
    steps(world, 60);
    PURR_CHECK(B(World_GetAwakeBodyCount)(world) == 0);
    B(Body_SetLinearVelocity)(lift, VEC(-3, 0));
    steps(world, 40);
    PURR_CHECK(x_of(lift) < -1.9f && x_of(far[0]) < 0.5f);
    PURR_CHECK(x_of(far[1]) == 30.0f);
    B(DestroyWorld)(world);
}

// ...and what the near one held up wakes as it's turned off, as what lies on one does, also where the near one is asleep by then
TEST(a_held_body_wakes_when_what_it_is_joined_to_is_turned_off)
{
    for (int asleep = 0; asleep < 2; asleep++) {
        const B(WorldId) world = world_new();
        const B(BodyId) lift = ball(world, 0, 0, 0), far[2] = {ball(world, 1.5f, 0, 0), ball(world, 30, 0, 0)};
        B(Body_SetType)(lift, B(_kinematicBody));
        join(world, lift, far[0]);
        steps(world, 1);
        B(World_HoldBodies)(world, far, 2);
        if (asleep) B(Body_SetAwake)(lift, false);
        B(Body_Disable)(lift);
        PURR_CHECK(!B(Body_IsEnabled)(lift) && B(Body_IsAwake)(far[0]) && !B(Body_IsAwake)(far[1]));
        PURR_CHECK(!B(World_IsHolding)(world)); // To be held again
        B(World_HoldBodies)(world, far, 2);
        steps(world, 2);
        PURR_CHECK(B(World_IsHolding)(world) && B(World_GetAwakeBodyCount)(world) == 0);
        B(DestroyWorld)(world);
    }
}

// A near body asleep that's joined to held ones isn't one of them: what pushes it moves it.
TEST(a_near_body_joined_to_held_ones_in_its_sleep_moves)
{
    const B(WorldId) world = world_new();
    const B(BodyId) near = ball(world, 0, 0, 0), pusher = ball(world, -2, 0, 0), far[2] = {ball(world, 1.5f, 0, 0), ball(world, 3, 0, 0)};
    join(world, far[0], far[1]);
    steps(world, 1);
    B(Body_SetAwake)(near, false);
    B(World_HoldBodies)(world, far, 2);
    join(world, near, far[0]);
    PURR_CHECK(!B(World_IsHolding)(world));
    B(World_HoldBodies)(world, far, 2);
    for (int i = 0; i < 60; i++) {
        B(Body_SetLinearVelocity)(pusher, VEC(3, 0));
        steps(world, 1);
    }
    PURR_CHECK(x_of(near) > 0.5f && x_of(pusher) < x_of(near));
    B(DestroyWorld)(world);
}

// The world as a client that let go of it makes it again from the match's image, which has the held bodies asleep
static void image_again(const B(WorldId) world)
{
#if HOLD_2D
    const int size = b2World_GetSnapshot(world, NULL, 0);
    uint8_t *image = malloc((size_t)size);
    PURR_REQUIRE(b2World_GetSnapshot(world, image, size) == size && b2World_Restore(world, image, size));
#else
    const int size = b3World_GetSnapshotAt(world, NULL, 0, NULL, NULL);
    uint8_t *image = malloc((size_t)size);
    PURR_REQUIRE(b3World_GetSnapshotAt(world, image, size, NULL, NULL) == size);
    const int shapes_size = b3World_GetSnapshotGeometry(world, NULL, 0);
    uint8_t *shapes = malloc((size_t)shapes_size + 1u);
    b3World_GetSnapshotGeometry(world, shapes, shapes_size);
    PURR_REQUIRE(b3World_Restore(world, image, size, shapes, shapes_size));
    free(shapes);
#endif
    free(image);
    PURR_CHECK(!B(World_IsHolding)(world));
}

// Bodies held, woken, pushed and destroyed at random, joined ones among them, in a world that's made again
// from its image now and then: every body that's held stays where it is
// and none is lost. (A build that asserts looks at the whole world after each.)
TEST(bodies_held_and_woken_at_random_stay_a_world)
{
    enum { COUNT = 400, SIDE = 20 };
    for (uint32_t seed = 1; seed <= 6; seed++) {
        uint32_t r = seed * 2654435761u;
#define RANDOM(n) (r ^= r << 13, r ^= r >> 17, r ^= r << 5, (int)(r % (uint32_t)(n)))
        const B(WorldId) world = world_new();
        static B(BodyId) all[COUNT], far[COUNT];
        static bool gone[COUNT];
        for (int i = 0; i < COUNT; i++) {
            all[i] = ball(world, (float)(i % SIDE) * 1.02f, (float)(i / SIDE) * 1.02f, (float)(RANDOM(200) - 100) * 0.02f);
            gone[i] = false;
            if (i % SIDE && RANDOM(12) == 0) join(world, all[i - 1], all[i]);
        }
        for (int round = 0; round < 40; round++) {
            steps(world, 1 + RANDOM(4));
            const float line = (float)RANDOM(SIDE);
            int count = 0;
            for (int i = 0; i < COUNT; i++) {
                if (!gone[i] && x_of(all[i]) > line) far[count++] = all[i];
            }
            B(World_HoldBodies)(world, far, count);
            static float was[COUNT];
            static bool still[COUNT];
            for (int i = 0; i < COUNT; i++) {
                still[i] = !gone[i] && !B(Body_IsAwake)(all[i]);
                if (still[i]) was[i] = x_of(all[i]);
            }
            for (int i = 0; i < COUNT; i++) { // Something awake goes at them
                if (!gone[i] && !still[i] && RANDOM(4) == 0) B(Body_SetLinearVelocity)(all[i], VEC((float)(RANDOM(800) - 200) * 0.01f, 0));
            }
            steps(world, 3);
            bool stayed = true, finite = true;
            for (int i = 0; i < COUNT; i++) {
                if (gone[i]) continue;
                finite &= isfinite(x_of(all[i])) && fabsf(x_of(all[i])) < 1000.0f;
                if (still[i] && !B(Body_IsAwake)(all[i])) stayed &= x_of(all[i]) == was[i];
            }
            PURR_CHECK(finite);
            PURR_CHECK(stayed);
            if (RANDOM(4) == 0) image_again(world);
            for (int k = RANDOM(4); k > 0; k--) {
                const int i = RANDOM(COUNT);
                if (gone[i]) continue;
                if (RANDOM(5) == 0) {
                    B(DestroyBody)(all[i]);
                    gone[i] = true;
                } else {
                    B(Body_SetAwake)(all[i], true);
                }
            }
        }
        B(DestroyWorld)(world);
    }
}
