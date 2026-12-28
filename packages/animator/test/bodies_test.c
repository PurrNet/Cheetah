#include <math.h>
#include <stdint.h>

#include "bodies.h"
#include "purr/pack.h"
#include "purr_test.h"

// Root motion applied to each thing that can have it, and shapes on bones (bodies.purr): the one Purr every frontend's
// animators are moved by.

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world w;

static purr_entity of(int which)
{
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (purr_has_Case(&w, e) && purr_get_Case(&w, e).which == which) return e;
    }
    return (purr_entity){0};
}

static void start(int ticks)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&w, 1.0f / 16.0f);
    for (int i = 0; i < ticks; i++) purr_world_tick(&w);
}

static int near(float a, float b) { return fabsf(a - b) < 1e-4f; }
// A quarter turn a second. Between two samples a turn is blended in a line, not along its arc, so a tick's is a little off
static int quarter(float v) { return fabsf(v - 1.5707964f) < 0.005f; }
static int at(purr_float3 v, float x, float y, float z) { return near(v.x, x) && near(v.y, y) && near(v.z, z); }

static Box3D_Body body(int which) { return purr_get_Box3D_Body(&w, of(which)); }
static Box2D_Body flat(int which) { return purr_get_Box2D_Body(&w, of(which)); }
static purr_float3 place(int which) { return purr_get_Transform(&w, of(which)).localPosition; }

// By its Transform: the way it faces, by its size, where its animator applies it
PURR_TEST(root_motion_moves_what_a_transform_places)
{
    start(2);
    const purr_float3 a = place(0);
    for (int i = 0; i < 8; i++) purr_world_tick(&w);
    const purr_float3 b = place(0);
    PURR_CHECK(near(b.x - a.x, 1) && near(b.y, 0) && near(b.z, 0)); // half the walk's meter, twice its size, z turned to x
    PURR_CHECK(at(place(1), 0, 0, 0));
}

// A body by the speed that gets it there over the tick, its fall its own
PURR_TEST(root_motion_is_a_bodys_speed_and_leaves_its_fall)
{
    start(8);
    PURR_CHECK(near(body(10).velocity.z, 2) && near(body(10).velocity.x, 0)); // beside a Transform, by its scale
    PURR_CHECK(body(24).velocity.y < -3);
    PURR_CHECK(body(10).velocity.y == body(24).velocity.y); // to the bit: as one no animator pushes
    PURR_CHECK(at(body(11).velocity, 0, 0, 2));
    PURR_CHECK(at(body(21).velocity, 1, 0, 0)); // its own place, turned a quarter
    PURR_CHECK(quarter(body(20).angularVelocity.y));
    PURR_CHECK(body(20).velocity.y == body(24).velocity.y);
    PURR_CHECK(at(body(23).velocity, 0, 0, 1)); // nothing pulls it: all of its motion is the clip's
    PURR_CHECK(at(body(13).velocity, 0, body(24).velocity.y, 1));
}

// One that doesn't move goes to its Transform, or is put there where it's its own place
PURR_TEST(root_motion_puts_a_body_that_does_not_move)
{
    start(1);
    const purr_float3 beside = place(12), own = body(22).position;
    for (int i = 0; i < 16; i++) purr_world_tick(&w);
    PURR_CHECK(at(body(12).velocity, 0, 0, 0) && near(place(12).z - beside.z, 2));
    const Box3D_Body turned = body(22);
    PURR_CHECK(at(turned.velocity, 0, 0, 0) && !near(turned.position.x, own.x));
}

// The fall is along the match's gravity, whichever way that is: a host's up is z in Unreal
PURR_TEST(root_motion_keeps_the_fall_along_gravity)
{
    start(1);
    w.Box3D_Physics.gravity = (purr_float3){0, 0, -10};
    const float before = body(10).velocity.z;
    for (int i = 0; i < 4; i++) purr_world_tick(&w);
    PURR_CHECK(body(10).velocity.z < before - 2); // it falls along z now, which the walk along z leaves be
    PURR_CHECK(near(body(10).velocity.y, 0));     // ...and its y is the clip's, which has none
    w.Box3D_Physics.gravity = (purr_float3){0, -6, -8};
    const purr_float3 was = body(10).velocity;
    purr_world_tick(&w);
    const purr_float3 is = body(10).velocity;
    // Along gravity it goes on falling, 10 a second faster each second
    PURR_CHECK(near((is.y * -0.6f + is.z * -0.8f) - (was.y * -0.6f + was.z * -0.8f), 10.0f / 16));
}

// A character by its own Move: up to the wall and no further, a Transform beside it or not
PURR_TEST(root_motion_walks_a_character_up_to_a_wall)
{
    start(48);
    PURR_CHECK(body(30).position.z > 0.4f && body(30).position.z < 0.6f);
    PURR_CHECK(place(31).z > 0.4f && place(31).z < 0.6f);
    PURR_CHECK(purr_get_Box3D_CharacterController(&w, of(30)).collisionFlags & 1);
    PURR_CHECK(place(32).z > 0.5f && place(32).z < 0.6f);
    PURR_CHECK(body(33).position.z > 0.6f && body(33).position.z < 0.7f);
    PURR_CHECK(body(34).position.z > 2.5f); // the wall's on a layer it doesn't meet
}

// A body that is its own place beside a Transform that follows it is moved as one with none, and its Transform is there too
PURR_TEST(root_motion_moves_a_body_its_transform_follows)
{
    start(1);
    const purr_float3 walked = body(37).position, still = body(38).position, own = body(22).position;
    const Box2D_Body flat_one = flat(45);
    for (int i = 0; i < 16; i++) purr_world_tick(&w);
    PURR_CHECK(near(body(37).position.x - walked.x, 1) && near(body(37).position.z, 0)); // The way the body faces, a meter in a second
    PURR_CHECK(at(place(37), body(37).position.x, body(37).position.y, body(37).position.z));
    PURR_CHECK(near(purr_get_Transform(&w, of(37)).localRotation.value.y, 0.70710678f));
    PURR_CHECK(near(body(38).position.z - still.z, 1) && near(place(38).z, body(38).position.z));
    PURR_CHECK(at(body(39).velocity, 0, 0, 1));
    PURR_CHECK(!near(body(22).position.x, own.x)); // (with no Transform, as before)
    PURR_CHECK(near(flat(45).angle - flat_one.angle, 1.5707964f) && near(place(45).x, flat(45).position.x) && flat(45).position.x > flat_one.position.x);
}

// One with no filter passes by a wall that leaves out layer 1, as its Move does, also while it lets bodies through and after
PURR_TEST(root_motion_meets_the_same_after_bodies_were_let_through)
{
    start(4);
    Box3D_CharacterController on = purr_get_Box3D_CharacterController(&w, of(36));
    PURR_CHECK(on.apart);
    on.detectCollisions = true;
    purr_set_Box3D_CharacterController(&w, of(36), on);
    for (int i = 0; i < 44; i++) purr_world_tick(&w);
    PURR_CHECK(!purr_get_Box3D_CharacterController(&w, of(36)).apart);
    PURR_CHECK(body(35).position.z > 2.5f && near(body(36).position.z, body(35).position.z));
}

// In 2D, a body's in its plane: its speed in x and y and its spin about z
PURR_TEST(root_motion_in_the_plane)
{
    start(1);
    purr_world_tick(&w);
    PURR_CHECK(quarter(flat(42).spin) && quarter(flat(40).spin));
    PURR_CHECK(near(hypotf(flat(42).velocity.x, flat(42).velocity.y), 1));
    PURR_CHECK(flat(40).velocity.y == flat(44).velocity.y && flat(44).velocity.y < 0);
    const Box2D_Body own = flat(43);
    const purr_float3 beside = place(41);
    for (int i = 0; i < 4; i++) purr_world_tick(&w);
    PURR_CHECK(near(flat(43).angle - own.angle, 1.5707964f / 4) && flat(43).position.x > own.position.x);
    PURR_CHECK(place(41).x > beside.x && near(flat(41).position.x, 10));
}

// A shape goes where its bone is on its body, turned with it and grown by its scale; the entity's others stay
PURR_TEST(shapes_go_with_their_bones)
{
    start(2);
    const float q = 0.70710678f;
    const Box3D_Box box = purr_get_Box3D_Box(&w, of(50));
    PURR_CHECK(at(box.offset, 1, 1, 1) && at(box.size, 2, 4, 6) && near(box.rotation.value.y, q));
    const Box3D_Sphere ball = purr_get_Box3D_Sphere(&w, of(51));
    PURR_CHECK(at(ball.offset, 1, 2, 2) && near(ball.radius, 0.5f));
    PURR_CHECK(at(purr_get_Box3D_Box(&w, of(51)).offset, 0, 9, 0));
    const Box3D_Capsule pill = purr_get_Box3D_Capsule(&w, of(52));
    PURR_CHECK(at(pill.offset, 1, 1, 0) && near(pill.radius, 0.5f) && near(pill.height, 1.5f)); // its size where the bone rests at that scale
    PURR_CHECK(near(fabsf(pill.rotation.value.y), 1));                                                 // a quarter turn of the animator, and of the bone
    const Box3D_HullCollider hull = purr_get_Box3D_HullCollider(&w, of(53));
    PURR_CHECK(at(hull.moveOffset, 0, 1, 1) && near(hull.moveRotation.value.y, q) && at(hull.moveScale, 2, 2, 2));
}

// ...and a whole body where its bone is in the world, wherever the animator's object is. The hand is at [0, 1, 1] on its
// model, turned a quarter
PURR_TEST(bodies_go_with_their_bones)
{
    start(2);
    const float q = 0.70710678f;
    // Half a meter on along the hand's z, twice grown: at [1, 1, 1], twice that on an object 1 up, on one turned a quarter
    const Box3D_Body held = body(54);
    PURR_CHECK(at(held.position, 202, 3, -2) && near(fabsf(held.rotation.value.y), 1));
    // [0, 1, 1] twice over, 1 on, on a body turned a quarter: three quarters in all
    const Box3D_Body on = body(56);
    PURR_CHECK(at(on.position, 213, 2, 0) && near(fabsf(on.rotation.value.y), q) && near(fabsf(on.rotation.value.w), q));
}
