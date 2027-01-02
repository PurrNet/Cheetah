// Unity's own Rigidbody and colliders baked into the simulation's physics (unity_physics.inc), from a project Unity
// 6000.0.85f2 saved (tests/unity_own_physics: MakeFixture.cs.txt made it, its project settings as that script left
// them): what each object becomes, what the bake says it can't carry and of which object, Fixed Timestep and gravity
// read from the project's settings, and Box3D in the build without a line of purr.packages.

#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L // fileno, dup
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "packages.h"
#include "sys.h"
#include "purr_test.h"
#include "unity_assets.h"
#include "unity_doll.h"
#include "unity_layer_matrix.h"
#include "unity_settings_unread.h"
#include "unity_twins.h"

#ifdef _WIN32
#include <io.h>
#define test_dup _dup
#define test_dup2 _dup2
#define test_fileno _fileno
#define test_close _close
#else
#include <unistd.h>
#define test_dup dup
#define test_dup2 dup2
#define test_fileno fileno
#define test_close close
#endif

#define PROJECT PURR_UNITY_OWN_PHYSICS_FIXTURE "/project"

static const unity_package box3d[] = {{PURR_BOX3D_PACKAGE, "Box3D"}};
// The fixture's yard has an object of Unity's 2D physics too (Flat), which is Box2D's (unity_physics2d.inc)
static const unity_package both[] = {{PURR_BOX3D_PACKAGE, "Box3D"}, {PURR_BOX2D_PACKAGE, "Box2D"}};

static const char *text_of(const unity_sources *s, const char *path)
{
    for (int i = 0; i < s->count; i++) {
        if (strcmp(s->items[i].path, path) == 0) return s->items[i].text;
    }
    return NULL;
}

// Whether the bake gives purr `first` before `then`: the files compile in the order given, which is the default order
// of their systems
static bool given_before(const unity_sources *s, const char *first, const char *then)
{
    int a = -1, b = -1;
    for (int i = 0; i < s->count; i++) {
        if (a < 0 && strcmp(s->items[i].path, first) == 0) a = i;
        if (b < 0 && strcmp(s->items[i].path, then) == 0) b = i;
    }
    if (a >= 0 && b > a) return true;
    printf("    %s is given at %d and %s at %d\n", first, a, then, b);
    return false;
}

// Whether the bake's text of `path` is what tests/unity_own_physics/expected has for it (the path and ".txt"), saying
// how it isn't. With PURR_UNITY_EXPECTED_UPDATE in the environment the file is written from the bake's text instead,
// for its difference to be read through before it's kept.
static bool reads_as_expected(const unity_sources *s, const char *path)
{
    char file[512];
    snprintf(file, sizeof file, PURR_UNITY_OWN_PHYSICS_FIXTURE "/expected/%s.txt", path);
    const char *got = text_of(s, path);
    if (got && getenv("PURR_UNITY_EXPECTED_UPDATE")) return sys_write_text(file, got);
    char *expected = sys_read_file(file, NULL);
    if (expected) {
        // A checkout may have given the file Windows' line ends
        size_t n = 0;
        for (const char *c = expected; *c; c++) {
            if (*c != '\r') expected[n++] = *c;
        }
        expected[n] = '\0';
    }
    const bool same = got && expected && strcmp(got, expected) == 0;
    if (!same) printf("    %s is:\n%s\n    not:\n%s\n", path, got ? got : "(missing)", expected ? expected : "(no file of what is expected)");
    free(expected);
    return same;
}

// Whether `text` has `part` in it, saying so where it hasn't.
static bool has(const char *text, const char *part)
{
    if (text && strstr(text, part)) return true;
    printf("    no '%s' in:\n%s\n", part, text ? text : "(missing)");
    return false;
}

static bool lacks(const char *text, const char *part)
{
    if (text && !strstr(text, part)) return true;
    printf("    '%s' in:\n%s\n", part, text ? text : "(missing)");
    return false;
}

// The bake of the project whose Assets folder is `assets`, and what it said on stderr, into `said` (its line ends
// '\n' alone). Gives whether it read it.
static bool bake_saying(const char *assets, const unity_package *packages, const int count, unity_sources *s,
                        char *said, const size_t capacity)
{
    said[0] = '\0';
    FILE *capture = tmpfile();
    if (!capture) return false;
    fflush(stderr);
    const int saved = test_dup(test_fileno(stderr));
    test_dup2(test_fileno(capture), test_fileno(stderr));
    const bool read = unity_assets_read(assets, packages, count, s);
    fflush(stderr);
    test_dup2(saved, test_fileno(stderr));
    test_close(saved);
    rewind(capture);
    size_t n = 0;
    for (int c; (c = fgetc(capture)) != EOF;) {
        if (c != '\r' && n + 1 < capacity) said[n++] = (char)c;
    }
    said[n] = '\0';
    fclose(capture);
    return read;
}

// The yard (MakeFixture.cs.txt says what each object is) as the simulation's physics: an object with a Rigidbody is
// an entity with a Box3D.Body, kinematic or dynamic, and a collider with none on it or above it is scenery, a static
// body; each collider a shape by its GameObject's scale, a child's on the body above it a part of that body. The
// whole text is the expected file's; the lines below are the ones each would catch a fault of by itself.
PURR_TEST(unity_own_physics_baked)
{
    unity_sources s;
    static char said[16384];
    PURR_REQUIRE(bake_saying(PROJECT "/Assets", both, 2, &s, said, sizeof said));
    PURR_CHECK(reads_as_expected(&s, "Assets/Fixture/Yard.unity"));
    PURR_CHECK(reads_as_expected(&s, "Assets/Fixture/Crate.prefab"));
    PURR_CHECK(reads_as_expected(&s, UNITY_PROJECT_PATH));
    const char *yard = text_of(&s, "Assets/Fixture/Yard.unity");
    // The floor, scaled (10, 1, 10), with nothing under it: a static body where Unity has it in the world, no
    // Transform, and its box by the scale
    PURR_CHECK(has(yard, "    entity Floor // Floor\n    {\n        UnityEngine.Source { asset = 7, node = 1 };\n"
                         "        Box3D.Body { type = Box3D.BodyType.Static, position = float3(0, -0.5, 0) };\n"
                         "        Box3D.Box { size = float3(10, 1, 10) };\n"));
    // A ramp turned 30 degrees about z, its box's center half a meter up its own y
    PURR_CHECK(has(yard, "        Box3D.Body { type = Box3D.BodyType.Static, position = float3(5, 0, 0), "
                         "rotation = quaternion(0, 0, 0.25881907, 0.9659259) };\n"
                         "        Box3D.Box { offset = float3(0, 0.5, 0) };\n"));
    // A ball scaled (2, 3, 1) of 2 kilograms, which falls: its sphere's radius by the largest scale, its center by the
    // scale, its drag Unity's (6000.0 saves it as m_Drag), no angular drag, and its mass the body's, whatever its
    // sphere's volume
    PURR_CHECK(has(yard, "        offered Transform { localPosition = float3(0, 4, 0), localRotation = quaternion(0, 0, 0, 1), "
                         "localScale = float3(2, 3, 1) };\n"
                         "        Box3D.Body { linearDamping = 0.5, mass = 2 };\n"
                         "        Box3D.Sphere { radius = 1.5, offset = float3(0, 0.75, 0) };\n"));
    // A kinematic platform, which code moves, with Unity's default angular drag and mass
    PURR_CHECK(has(yard, "        Box3D.Body { type = Box3D.BodyType.Kinematic, angularDamping = 0.05, mass = 1 };\n"
                         "        Box3D.Box { size = float3(4, 0.5, 4) };\n"));
    // A floater with no gravity and continuous collision (a bullet), and a capsule 3 high
    PURR_CHECK(has(yard, "        Box3D.Body { gravityScale = 0, angularDamping = 0.05, bullet = true, mass = 1 };\n"
                         "        Box3D.Capsule { height = 3 };\n"));
    // A static trigger: a sensor, of no density, which a static body has none of
    PURR_CHECK(has(yard, "    entity Zone // Zone\n    {\n        UnityEngine.Source { asset = 7, node = 6 };\n"
                         "        Box3D.Body { type = Box3D.BodyType.Static, position = float3(0, 1, -3) };\n"
                         "        Box3D.Box { sensor = true };\n"));
    // A cart of 1 kilogram: its wheel and its fin parts of it, each shape where its object puts it on the cart, the
    // fin's turned as its object is, 45 degrees about y; its sensor child of no mass, which the other three spread
    PURR_CHECK(has(yard, "        Box3D.Body { angularDamping = 0.05, mass = 1 };\n        Box3D.Box;\n"));
    PURR_CHECK(has(yard, "            Box3D.Part;\n            Box3D.Sphere { radius = 0.25, offset = float3(1, -0.5, 0) };\n"));
    PURR_CHECK(has(yard, "            Box3D.Part;\n            Box3D.Box { offset = float3(0, 0.5, -1), "
                         "rotation = quaternion(0, 0.38268346, 0, 0.9238795) };\n"));
    PURR_CHECK(has(yard, "            Box3D.Part;\n            Box3D.Sphere { density = 0, sensor = true };\n"));
    // Each collider on its object's layer, the layer's bit its category and its mask the layers its row of the
    // project's Layer Collision Matrix meets, with bit 32, the queries': the floor on Default, which meets every layer;
    // the zone on Ignore Raycast (2), and the fin a part of the cart on layer 9 of its own GameObject's while the cart
    // is on Default, two layers the matrix has meet nothing of each other (Physics.IgnoreLayerCollision(2, 9))
    PURR_CHECK(has(yard, "        Box3D.Box { size = float3(10, 1, 10) };\n"
                         "        Box3D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n"));
    PURR_CHECK(has(yard, "        Box3D.Box { sensor = true };\n"
                         "        Box3D.CollisionFilter { category = 4, mask = 0x1FFFFFDFF };\n"));
    PURR_CHECK(has(yard, "        Box3D.Body { angularDamping = 0.05, mass = 1 };\n        Box3D.Box;\n"
                         "        Box3D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n        entity Wheel // Wheel\n"));
    PURR_CHECK(has(yard, "            Box3D.Box { offset = float3(0, 0.5, -1), rotation = quaternion(0, 0.38268346, 0, 0.9238795) };\n"
                         "            Box3D.CollisionFilter { category = 512, mask = 0x1FFFFFFFB };\n"));
    // A crate prefab placed on a shelf, its mass made 6 there: the shelf is scenery that keeps its Transform, which
    // the crate under it is placed by; the crate a body of the prefab's damping and 6 kilograms
    PURR_CHECK(has(yard, "        offered Transform { localPosition = float3(-3, 0, -3), localRotation = quaternion(0, 0, 0, 1), "
                         "localScale = float3(1, 1, 1) };\n"
                         "        Box3D.Body { type = Box3D.BodyType.Static };\n        Box3D.Box;\n"
                         "        Box3D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n        entity Heavy // Heavy\n"));
    PURR_CHECK(has(yard, "            Box3D.Body { linearDamping = 0.25, angularDamping = 0.5, mass = 6 };\n"
                         "            Box3D.Box { size = float3(1, 2, 1) };\n"));
    // The same crate with its Rigidbody removed: scenery where it's placed
    PURR_CHECK(has(yard, "        Box3D.Body { type = Box3D.BodyType.Static, position = float3(6, 1, 6) };\n"
                         "        Box3D.Box { size = float3(1, 2, 1) };\n"));
    // A ball frozen in its position along x and z and its turning about x and z (Constraints 2 | 8 | 16 | 64): the
    // package's locks of the same axes, each bit its own
    PURR_CHECK(has(yard, "        Box3D.Body { angularDamping = 0.05, mass = 1 };\n"
                         "        Box3D.BodySettings { lockPositionX = true, lockPositionZ = true, lockRotationX = true, "
                         "lockRotationZ = true };\n"
                         "        Box3D.Sphere;\n"));
    // A capsule only 0.5 high, as high as it's wide: a sphere; and one along x 1 long, as long as it's wide: a sphere
    // too, unturned
    PURR_CHECK(has(yard, "        Box3D.Body { type = Box3D.BodyType.Static, position = float3(2, 0.5, 6) };\n        Box3D.Sphere;\n"));
    PURR_CHECK(has(yard, "    entity Pipe // Pipe\n    {\n        UnityEngine.Source { asset = 7, node = 14 };\n"
                         "        Box3D.Body { type = Box3D.BodyType.Static, position = float3(0, 0.5, 6) };\n        Box3D.Sphere;\n"));
    // Two boxes on one object: the first in the Inspector, at the object's center, its own; the second one more part
    // of its body, an entity under it whose Transform is the object's place, which keeps the object's Transform
    PURR_CHECK(has(yard, "        offered Transform { localPosition = float3(-8, 0.5, 0), localRotation = quaternion(0, 0, 0, 1), "
                         "localScale = float3(1, 1, 1) };\n"
                         "        Box3D.Body { type = Box3D.BodyType.Static };\n        Box3D.Box;\n"
                         "        Box3D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n"
                         "        entity BoxCollider_2 // Twin's second BoxCollider\n        {\n"
                         "            offered Transform { localPosition = float3(0, 0, 0), localRotation = quaternion(0, 0, 0, 1), "
                         "localScale = float3(1, 1, 1) };\n"
                         "            Box3D.Part;\n            Box3D.Box { offset = float3(0, 1, 0) };\n"
                         "            Box3D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n        }\n"));
    // A material of Rubber, averaged: its Dynamic Friction and Bounciness, and nothing said
    PURR_CHECK(has(yard, "        Box3D.Body { type = Box3D.BodyType.Static, position = float3(-8, 0.5, -6) };\n"
                         "        Box3D.Sphere { friction = 0.9, bounce = 0.8 };\n"));
    // The 2D object, a Rigidbody2D and a CircleCollider2D: Box2D's (unity_own_physics2d_test.c has the rest of 2D)
    PURR_CHECK(has(yard, "    entity Flat // Flat\n"));
    PURR_CHECK(has(yard, "        Box2D.Body { angularDamping = 0.05 };\n        Box2D.Circle { density = 1.27323954, friction = 0.4 };\n"));
    // The rock's MeshCollider of Unity's cube: a static body of its own, its mesh the one the editor exported
    // (Library/Purr/meshes, as the editor writes it), named as an asset of the game's
    PURR_CHECK(has(yard, "        Box3D.Body { type = Box3D.BodyType.Static, position = float3(-6, 0, 6) };\n"
                         "        Box3D.MeshCollider { baked = UnityEngine.Meshes.M_0000000000000000e000000000000000_10202 };\n"));
    PURR_CHECK(reads_as_expected(&s, UNITY_MESHES_PATH));
    PURR_CHECK(has(s.meshes, "0000000000000000e000000000000000 10202\n"));
    // What isn't carried is no entity of the physics': the debris Unity keeps (UnityOnlyPhysics, and its shard under
    // it), the disabled collider and the inactive object
    static const char *const not_entities[] = {"entity Debris", "Shard", "entity Off", "Asleep"};
    for (size_t i = 0; i < sizeof not_entities / sizeof not_entities[0]; i++) PURR_CHECK(lacks(yard, not_entities[i]));
    // ...and nothing is said of what Unity keeps, or of the inactive object, or of what is carried now: the rock's
    // mesh, a capsule along x, two boxes on one object, a material, a turned part, the 2D object
    PURR_CHECK(lacks(said, "Rock") && lacks(said, "Pipe") && lacks(said, "Twin") && lacks(said, "Bouncy") && lacks(said, "Fin")
               && lacks(said, "Flat"));
    PURR_CHECK(lacks(said, "Locked (\"Locked\")") && lacks(said, "Constraints"));
    PURR_CHECK(lacks(said, "Debris") && lacks(said, "Shard") && lacks(said, "Asleep") && lacks(said, "Off"));
    PURR_CHECK(lacks(said, "error"));
    // The project's settings: gravity (0, -20, 0) with a bounce threshold of 3
    const char *settings = text_of(&s, UNITY_PROJECT_PATH);
    PURR_CHECK(lacks(settings, "tickRate")); // Fixed Timestep is 0.025 there, and is Unity's own physics' alone
    PURR_CHECK(has(settings, "        physics.gravity = float3(0, -20, 0);\n        physics.bounceSpeed = 3;\n        Box3D.SetSpinLimit(physics, 50);\n"));
    unity_sources_free(&s);
}

// Bodies with no solid collider to spread their mass over (Mass.unity, MakeFixture.cs.txt's MakeMass): a Rigidbody has
// its mass whatever its colliders, on its Body, and its triggers spread it where it has nothing else, its own or a
// child's; one with no collider the simulation has at all is said, with what to do, unless it's kinematic
PURR_TEST(unity_own_physics_mass_without_a_solid_collider)
{
    unity_sources s;
    static char said[16384];
    PURR_REQUIRE(bake_saying(PROJECT "/Assets", both, 2, &s, said, sizeof said));
    PURR_CHECK(reads_as_expected(&s, "Assets/Fixture/Mass.unity"));
    const char *mass = text_of(&s, "Assets/Fixture/Mass.unity");
    // A trigger sphere of a 2 kilogram Rigidbody: a sensor of Box3D's density, which spreads the 2 kilograms
    PURR_CHECK(has(mass, "        Box3D.Body { angularDamping = 0.05, mass = 2 };\n"
                         "        Box3D.Sphere { sensor = true };\n"));
    // A child's trigger box under a 3 kilogram Rigidbody: a part of it that spreads its mass
    PURR_CHECK(has(mass, "        Box3D.Body { angularDamping = 0.05, mass = 3 };\n"));
    PURR_CHECK(has(mass, "            Box3D.Part;\n"
                         "            Box3D.Box { size = float3(1, 2, 1), offset = float3(0, 1, 0), sensor = true };\n"));
    PURR_CHECK(has(said, "Assets/Fixture/Mass.unity: warning: Lone (\"Lone\") has a PurrRigidbody and no simulated "
                         "collider, so torque doesn't turn it and nothing hits it. Add a BoxCollider, SphereCollider "
                         "or CapsuleCollider (a trigger if nothing should hit it), or turn on Is Kinematic\n"));
    PURR_CHECK(has(said, "Assets/Fixture/Mass.unity: warning: Meshy (\"Meshy\") has a MeshCollider with no Mesh, "));
    PURR_CHECK(has(said, "Assets/Fixture/Mass.unity: warning: Meshy (\"Meshy\") has a PurrRigidbody and no simulated "
                         "collider, so torque doesn't turn it and nothing hits it. Add a BoxCollider, SphereCollider "
                         "or CapsuleCollider (a trigger if nothing should hit it), or turn on Is Kinematic"));
    PURR_CHECK(lacks(said, "Carried") && lacks(said, "Ghost") && lacks(said, "Holder") && lacks(said, "Held"));
    unity_sources_free(&s);
}

// Shapes as Unity makes them (Shapes.unity and Dumbbell.prefab, MakeFixture.cs.txt's MakeShapes): each collider
// where and as turned as Unity has it on its body, through objects turned and scaled between; capsules along X and Z;
// scales that aren't the same on every axis; several colliders of a kind on one object, in a prefab and as its
// instances change them; a Rigidbody's own mass and center of mass; and Physics Materials,
// whose combine modes are the match's (Mixing)
PURR_TEST(unity_own_physics_shapes)
{
    unity_sources s;
    static char said[16384];
    PURR_REQUIRE(bake_saying(PROJECT "/Assets", both, 2, &s, said, sizeof said));
    PURR_CHECK(reads_as_expected(&s, "Assets/Fixture/Shapes.unity"));
    PURR_CHECK(reads_as_expected(&s, "Assets/Fixture/Dumbbell.prefab"));
    const char *shapes = text_of(&s, "Assets/Fixture/Shapes.unity");
    // An L of two boxes on one object: the foot, first in the Inspector, the body's own; the leg one more part of it,
    // where the object is
    PURR_CHECK(has(shapes, "        Box3D.Body { angularDamping = 0.05, mass = 4 };\n"
                           "        Box3D.Box { size = float3(2, 0.5, 0.5), offset = float3(0.75, -0.75, 0) };\n"
                           "        Box3D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n"
                           "        entity BoxCollider_2 // L's second BoxCollider\n        {\n"
                           "            offered Transform { localPosition = float3(0, 0, 0), localRotation = quaternion(0, 0, 0, 1), "
                           "localScale = float3(1, 1, 1) };\n"
                           "            Box3D.Part;\n            Box3D.Box { size = float3(0.5, 2, 0.5) };\n"
                           "            Box3D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n        }\n"));
    // A hand under an elbow (turned a quarter about y, scaled 2) on an arm turned 30 degrees about z: its box and its
    // capsule along Z where the elbow's scale and both turns put them in the arm's frame, which the arm's own turn
    // isn't in, each turned as the hand is (the capsule a quarter more onto its z)
    PURR_CHECK(has(shapes, "            Box3D.Box { size = float3(1, 0.5, 2), offset = float3(2.35355353, -0.353553414, 0), "
                           "rotation = quaternion(0.270598119, 0.653281578, -0.270598119, 0.653281578) };\n"
                           "            Box3D.Capsule { radius = 0.2, height = 1.6, offset = float3(2.28284287, 0.282842696, 0), "
                           "rotation = quaternion(0.653281599, 0.270598069, -0.653281599, 0.270598069) };\n"));
    // A capsule along X that rolls, turned a quarter about z onto it; one along Z, a quarter about x
    PURR_CHECK(has(shapes, "        Box3D.Body { angularDamping = 0.05, mass = 1 };\n"
                           "        Box3D.Capsule { radius = 0.25, rotation = quaternion(0, 0, -0.707106781, 0.707106781) };\n"));
    PURR_CHECK(has(shapes, "        Box3D.Capsule { radius = 0.2, height = 3, rotation = quaternion(0.707106781, 0, 0, 0.707106781) };\n"));
    // Scales not the same on every axis: a sphere by the largest (1.5); a capsule along X scaled (2, 1, 3), long by its
    // axis's 2 and wide by the larger across it, 3
    PURR_CHECK(has(shapes, "        Box3D.Body { type = Box3D.BodyType.Static, position = float3(0, 0.75, 4) };\n"
                           "        Box3D.Sphere { radius = 0.75 };\n"));
    PURR_CHECK(has(shapes, "        Box3D.Capsule { radius = 1.5, height = 4, rotation = quaternion(0, 0, -0.707106781, 0.707106781) };\n"));
    // A box turned 45 degrees under an object scaled (2, 1, 1), which shears it: left out and said; the sphere beside
    // it by the largest of Unity's lossy scale, (1.5, 1, 1.5)
    PURR_CHECK(has(shapes, "        Box3D.Body { type = Box3D.BodyType.Static, position = float3(8, 0.5, 4), "
                           "rotation = quaternion(0, 0.38268346, 0, 0.9238795) };\n"
                           "        Box3D.Sphere { radius = 0.375 };\n"
                           "        Box3D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n    }\n"));
    PURR_CHECK(has(said, "Assets/Fixture/Shapes.unity: warning: Slanted (\"Squashed/Slanted\") has a BoxCollider "
                         "sheared by its rotation and an uneven scale above it, so it's left out of the simulation. "
                         "Scale the objects above it evenly, or don't rotate it under them\n"));
    // A PurrRigidbody of 5 kilograms with its own center of mass
    PURR_CHECK(has(shapes, "        Box3D.Body { angularDamping = 0.05, mass = 5, automaticCenterOfMass = false, "
                           "centerOfMass = float3(0, -0.25, 0) };\n        Box3D.Box;\n"));
    // Materials: their Dynamic Friction and Bounciness, and how they combine: Ice's Minimum, Glue's Multiply of both,
    // Even's Minimum of both, and Felt's Maximum, whose Average is Unity's default and written nowhere
    PURR_CHECK(has(shapes, "        Box3D.Body { type = Box3D.BodyType.Static, position = float3(-8, 0.5, -8) };\n"
                           "        Box3D.Box { friction = 0.05 };\n"
                           "        Box3D.Mixing { friction = Box3D.Mix.Minimum };\n"));
    PURR_CHECK(has(shapes, "        Box3D.Box { friction = 1, bounce = 0.5 };\n"
                           "        Box3D.Mixing { friction = Box3D.Mix.Multiply, bounce = Box3D.Mix.Multiply };\n"));
    PURR_CHECK(has(shapes, "        Box3D.Body { type = Box3D.BodyType.Static, position = float3(-4, 0.5, -8) };\n        Box3D.Box;\n"
                           "        Box3D.Mixing { friction = Box3D.Mix.Minimum, bounce = Box3D.Mix.Minimum };\n"));
    PURR_CHECK(has(shapes, "        Box3D.Box { friction = 0.3, bounce = 0.2 };\n        Box3D.Mixing { bounce = Box3D.Mix.Maximum };\n"));
    PURR_CHECK(lacks(said, "IceBox") && lacks(said, "GlueBox") && lacks(said, "EvenBox") && lacks(said, "FeltBox"));
    // The dumbbell prefab: its second sphere one more part. An instance that makes that sphere larger and adds a third
    // has both, each its own; one that takes the first off has the second as the object's own, and no part. The
    // dumbbell is on layer 9, and each part with it, as a second collider is on its GameObject's
    const char *dumbbell = text_of(&s, "Assets/Fixture/Dumbbell.prefab");
    PURR_CHECK(has(dumbbell, "    Box3D.Body { angularDamping = 0.05, mass = 2 };\n"
                             "    Box3D.Sphere { radius = 0.25, offset = float3(-0.75, 0, 0) };\n"
                             "    Box3D.Capsule { radius = 0.05, height = 1.5, rotation = quaternion(0, 0, -0.707106781, 0.707106781) };\n"
                             "    Box3D.CollisionFilter { category = 512, mask = 0x1FFFFFFFB };\n"
                             "    entity SphereCollider_2 // Dumbbell's second SphereCollider\n"));
    PURR_CHECK(has(dumbbell, "        Box3D.Sphere { radius = 0.25, offset = float3(0.75, 0, 0) };\n"
                             "        Box3D.CollisionFilter { category = 512, mask = 0x1FFFFFFFB };\n"));
    PURR_CHECK(has(shapes, "            Box3D.Sphere { radius = 0.4, offset = float3(0.75, 0, 0) };\n"
                           "            Box3D.CollisionFilter { category = 512, mask = 0x1FFFFFFFB };\n        }\n"
                           "        entity SphereCollider_3 // Barbell's third SphereCollider\n"));
    PURR_CHECK(has(shapes, "            Box3D.Sphere { radius = 0.1, offset = float3(0, 0.5, 0) };\n"));
    PURR_CHECK(has(shapes, "        Box3D.Body { angularDamping = 0.05, mass = 2 };\n"
                           "        Box3D.Sphere { radius = 0.25, offset = float3(0.75, 0, 0) };\n"
                           "        Box3D.Capsule { radius = 0.05, height = 1.5, rotation = quaternion(0, 0, -0.707106781, 0.707106781) };\n"
                           "        Box3D.CollisionFilter { category = 512, mask = 0x1FFFFFFFB };\n"
                           "    }\n}\n"));
    // Nothing else said of the shapes: what Unity does the simulation does
    static const char *const quiet[] = {"\"L\"", "Arm", "Hand", "Roller", "Rail", "Egg", "Log", "Weighted", "Dumbbell", "Lifted",
                                        "Barbell", "Halved", "error"};
    for (size_t i = 0; i < sizeof quiet / sizeof quiet[0]; i++) PURR_CHECK(lacks(said, quiet[i]));
    unity_sources_free(&s);
}

// Unity's joints (Joints.unity, the rigs unity/Physics's Setup.cs makes, as Unity 6000.0.85f2 saved them, and cases
// made from copies of them; Chain.prefab): each an entity under its object's with the Box3D package's Joint and the
// type that does what Unity's does, `b` the joint's object and `a` its connected body or a static body of the joint's
// own, the two frames one as the game starts and turned onto the axes the type's joint turns or slides along
PURR_TEST(unity_own_physics_joints)
{
    unity_sources s;
    static char said[16384];
    PURR_REQUIRE(bake_saying(PROJECT "/Assets", both, 2, &s, said, sizeof said));
    PURR_CHECK(reads_as_expected(&s, "Assets/Fixture/Joints.unity"));
    PURR_CHECK(reads_as_expected(&s, "Assets/Fixture/Chain.prefab"));
    const char *joints = text_of(&s, "Assets/Fixture/Joints.unity");
    // A hinge about z to the world: a static body where the anchor is under the object, both frames there and turned
    // a quarter about z (Box3D's revolute joint turns about its frame's z, Unity's hinge about its axis, z here, and the
    // frame's x is the object's y)
    PURR_CHECK(has(joints, "        entity HingeJoint // Pendulum's first HingeJoint\n        {\n"
                           "            offered Transform { localPosition = float3(-1.5, 1.5, 0), localRotation = quaternion(0, 0, 0, 1), "
                           "localScale = float3(1, 1, 1) };\n"
                           "            Box3D.Body { type = Box3D.BodyType.Static };\n"
                           "            Box3D.Joint { a = this, b = Pendulum, anchorB = float3(-1.5, 1.5, 0), "
                           "rotationA = quaternion(0, 0, 0.707106781, 0.707106781), rotationB = quaternion(0, 0, 0.707106781, 0.707106781) };\n"
                           "            Box3D.RevoluteJoint;\n        }\n"));
    // Its motor in radians a second; its limits in radians; its spring of 100 newton meters a radian and a damper of 5
    // the drive beside it, as they are
    PURR_CHECK(has(joints, "            Box3D.RevoluteJoint { enableMotor = true, motorSpeed = 3.14159265, maxMotorTorque = 100 };\n"));
    PURR_CHECK(has(joints, "            Box3D.RevoluteJoint { enableLimit = true, lowerAngle = -0.34906585, upperAngle = 0.785398163 };\n"));
    PURR_CHECK(has(joints, "            Box3D.RevoluteJoint;\n            Box3D.JointDrive { stiffness = 100, damping = 5 };\n"));
    // A SpringJoint of 200 a meter, its Min and Max Distance 0: a distance joint as long as its
    // Tolerance, 0.025, which PhysX's spring pulls from (the package refuses a length of 0, and its default is 1),
    // pulling alone, its spring Unity's; one between 0.5 and 2 from a Connected Anchor in the world, set by hand: a
    // static body there, 2.025 long, pulling alone, and the Min Distance said
    PURR_CHECK(has(joints, "            Box3D.Joint { a = this, b = Hung, anchorB = float3(0, 0.25, 0) };\n"
                           "            Box3D.DistanceJoint { length = 0.025, upperSpringForce = 0 };\n            Box3D.JointDrive { stiffness = 200, damping = 5 };\n"));
    PURR_CHECK(has(joints, "        entity SpringJoint // Roped's first SpringJoint\n        {\n"
                           "            Box3D.Body { type = Box3D.BodyType.Static, position = float3(5, 10, -14) };\n"
                           "            Box3D.Joint { a = this, b = Roped, anchorB = float3(0, 0.25, 0) };\n"
                           "            Box3D.DistanceJoint { length = 2.025, upperSpringForce = 0 };\n            Box3D.JointDrive { stiffness = 200, damping = 5 };\n"));
    PURR_CHECK(has(said, "Assets/Fixture/Joints.unity: warning: Roped (\"Roped\") has a PurrSpringJoint with "
                         "unsupported settings, so in the simulation: Min Distance is ignored. Change these, or add "
                         "UnityOnlyPhysics to keep Unity's physics\n"));
    // A CharacterJoint twisting about x and swinging 30 degrees each way: a spherical joint whose frames' z is the
    // twist axis and x the swing axis, a cone of 30 degrees and Unity's twist limits
    PURR_CHECK(has(joints, "rotationA = quaternion(0.5, 0.5, 0.5, 0.5), rotationB = quaternion(0.5, 0.5, 0.5, 0.5) };\n"
                           "            Box3D.SphericalJoint { enableConeLimit = true, coneAngle = 0.523598776, enableTwistLimit = true, "
                           "lowerTwistAngle = -0.34906585, upperTwistAngle = 1.22173048 };\n"));
    // A FixedJoint to another body: a weld, `a` the connected body and its frame where the joint's object is on it
    PURR_CHECK(has(joints, "        entity FixedJoint // WeldedTo's first FixedJoint\n        {\n"
                           "            Box3D.Joint { a = Welded, b = WeldedTo, anchorA = float3(1.5, 0, 0) };\n"
                           "            Box3D.WeldJoint;\n        }\n"));
    // ...and to the world: a weld to a static body where the object is
    PURR_CHECK(has(joints, "            Box3D.Joint { a = this, b = Held };\n            Box3D.WeldJoint;\n"));
    // A ConfigurableJoint of X Motion alone Limited along Unity's y: a prismatic joint whose frame's x is that axis
    // (its secondary axis is along it too, so the object's z is the frame's y), a meter either way
    PURR_CHECK(has(joints, "            Box3D.Joint { a = this, b = Slider, rotationA = quaternion(0.5, 0.5, 0.5, 0.5), rotationB = quaternion(0.5, 0.5, 0.5, 0.5) };\n"
                           "            Box3D.PrismaticJoint { enableLimit = true, lowerTranslation = -1, upperTranslation = 1 };\n"));
    // ...free every way: a filter that keeps two bodies from touching; with Enable Collision, nothing, and not said
    PURR_CHECK(has(joints, "            Box3D.Joint { a = Welded, b = Ghost, anchorA = float3(0, 1.5, 0) };\n            Box3D.FilterJoint;\n"));
    PURR_CHECK(has(joints, "    entity Twin // Twin\n") && lacks(said, "Twin"));
    // ...of motions it has no joint for (a cylinder, sliding and turning along X): not joined, and said with its own
    // and those it has
    PURR_CHECK(has(said, "Assets/Fixture/Joints.unity: warning: Twisted (\"Twisted\") has a PurrConfigurableJoint "
                         "with unsupported motions (X Free, Y Locked, Z Locked, Angular X Free, Angular Y Locked, "
                         "Angular Z Locked), so it isn't joined. Use a weld (all Locked), hinge (all Locked but one "
                         "angular), ball joint (linear Locked), slider (all Locked but one linear), rope (linear "
                         "Limited, angular Free) or all Free, or add UnityOnlyPhysics to keep Unity's physics\n"));
    // A hinge connected to a body UnityOnlyPhysics keeps: not joined, and said
    PURR_CHECK(has(said, "Assets/Fixture/Joints.unity: warning: Tethered (\"Tethered\") has a PurrHingeJoint with a "
                         "Connected Body, Keeper, that has UnityOnlyPhysics, so it isn't joined. Add UnityOnlyPhysics "
                         "to this object too, or remove it from Keeper\n"));
    PURR_CHECK(lacks(joints, "a = Keeper") && lacks(joints, "b = Twisted") && lacks(joints, "entity Keeper"));
    // A motor's hinge that spins free and breaks: joined, measured over the step and broken past its Break Force (its
    // Break Torque infinite: none), and what it doesn't carry said
    PURR_CHECK(has(joints, "b = Brittle, rotationA = quaternion(0, 0, 0.707106781, 0.707106781), rotationB = quaternion(0, 0, "
                           "0.707106781, 0.707106781) };\n            Box3D.RevoluteJoint { enableMotor = true, motorSpeed = "
                           "3.14159265, maxMotorTorque = 100 };\n            Box3D.Measured { breakForce = 500, own = true };\n"));
    PURR_CHECK(has(said, "Assets/Fixture/Joints.unity: warning: Brittle (\"Brittle\") has a PurrHingeJoint with "
                         "unsupported settings, so in the simulation: Free Spin is ignored, so its motor also brakes. "
                         "Change these, or add UnityOnlyPhysics to keep Unity's physics\n"));
    // A joint that never breaks is measured by nothing
    PURR_CHECK(lacks(joints, "breakTorque") && lacks(said, "never breaks"));
    // The prefab's hinge from Link to Top, kinematic, each frame on its body; its instance here hinged to Welded
    // instead (a change of the instance's Connected Body)
    const char *chain = text_of(&s, "Assets/Fixture/Chain.prefab");
    PURR_CHECK(has(chain, "            Box3D.Joint { a = Top, b = Link, anchorA = float3(0, -0.5, 0), anchorB = float3(0, 0.5, 0), "));
    PURR_CHECK(has(joints, "            Box3D.Joint { a = Welded, b = Link, anchorA = float3(0, -2, 0), anchorB = float3(0, 0.5, 0), "));
    // Nothing else said of the joints: each rig Unity's setup makes is carried whole
    static const char *const quiet[] = {"Pendulum", "Wheel", "\"Bar\"", "SprungBar", "\"Hung\"", "Limb", "Welded", "Slider", "Held", "Ghost", "Link", "error"};
    for (size_t i = 0; i < sizeof quiet / sizeof quiet[0]; i++) PURR_CHECK(lacks(said, quiet[i]));
    unity_sources_free(&s);
}

// A prefab Unity 6000.6 saved, whose Rigidbody's drags are m_LinearDamping and m_AngularDamping where 6000.0's are
// m_Drag and m_AngularDrag (Crate.prefab): the same body either way
PURR_TEST(unity_own_physics_saved_by_either_editor)
{
    unity_sources s;
    static char said[4096];
    PURR_REQUIRE(bake_saying(PROJECT "/Assets", both, 2, &s, said, sizeof said));
    static const char body[] = "    Box3D.Body { linearDamping = 0.25, angularDamping = 0.5, mass = 3 };\n"
                               "    Box3D.Box { size = float3(1, 2, 1) };\n";
    PURR_CHECK(has(text_of(&s, "Assets/Fixture/Crate.prefab"), body));
    PURR_CHECK(has(text_of(&s, "Assets/Fixture/CrateNewer.prefab"), body));
    unity_sources_free(&s);
}

// Writes `text` to `file` under `root`, making its folders
static void put(const char *root, const char *file, const char *text)
{
    char *path = path_join(root, file);
    char *dir = path_dir(path);
    sys_mkdirs(dir);
    sys_write_text(path, text);
    free(dir);
    free(path);
}

static char *scratch(const char *name)
{
    char *root = path_join(PURR_UNITY_OWN_PHYSICS_SCRATCH, name);
    sys_remove_tree(root);
    sys_mkdirs(root);
    return root;
}

// Twin's two boxes the other way round in the Inspector (the scene as Unity saved it, the two lines of its GameObject's
// m_Component swapped by hand): the box read first from the file is now the first in the Inspector, the object's own,
// its center a meter up, and the other the second, one more part
PURR_TEST(unity_own_physics_two_of_a_kind_in_the_inspectors_order)
{
    char *root = scratch("inspector");
    char *yard = sys_read_file(PROJECT "/Assets/Fixture/Yard.unity", NULL);
    PURR_REQUIRE(yard != NULL);
    char *first = strstr(yard, "  - component: {fileID: 886790971}\n  - component: {fileID: 886790970}\n");
    PURR_REQUIRE(first != NULL);
    memcpy(first, "  - component: {fileID: 886790970}\n  - component: {fileID: 886790971}\n", 70);
    put(root, "Assets/Yard.unity", yard);
    free(yard);
    static const char *const kept[] = {"Yard.unity.meta", "Crate.prefab", "Crate.prefab.meta"};
    for (size_t i = 0; i < sizeof kept / sizeof kept[0]; i++) {
        char from[512], to[512];
        snprintf(from, sizeof from, PROJECT "/Assets/Fixture/%s", kept[i]);
        snprintf(to, sizeof to, "%s/Assets/%s", root, kept[i]);
        PURR_CHECK(sys_copy_file(from, to));
    }
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[16384];
    PURR_REQUIRE(bake_saying(assets, both, 2, &s, said, sizeof said));
    PURR_CHECK(has(text_of(&s, "Assets/Yard.unity"), "        Box3D.Body { type = Box3D.BodyType.Static };\n"
                                                     "        Box3D.Box { offset = float3(0, 1, 0) };\n"
                                                     "        Box3D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n"
                                                     "        entity BoxCollider_2 // Twin's second BoxCollider\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Yard.unity"), "            Box3D.Part;\n            Box3D.Box;\n"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// How many times `what` is in `in`
static int times(const char *in, const char *what)
{
    int count = 0;
    for (const char *at = in ? strstr(in, what) : NULL; at; at = strstr(at + 1, what)) count++;
    return count;
}

// An entity's Mixing is all its shapes', so of one object's colliders those whose materials combine otherwise than the first
// solid one's are each a part of their own, with its own: a box of no material, a sphere of Ice, which combines friction by
// Minimum, and a trigger capsule of Ice, which mixes with nothing. Where they combine alike, both are the object's.
PURR_TEST(unity_own_physics_colliders_that_combine_otherwise)
{
    char *root = scratch("combine");
    put(root, "Assets/Ice.physicMaterial", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!134 &13400000\nPhysicMaterial:\n"
                                           "  m_Name: Ice\n  dynamicFriction: 0.05\n  staticFriction: 0.05\n  bounciness: 0\n"
                                           "  frictionCombine: 2\n  bounceCombine: 0\n");
    put(root, "Assets/Ice.physicMaterial.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000009\n");
#define ICE "  m_Material: {fileID: 13400000, guid: 7e570000000000000000000000000009, type: 2}\n"
#define ITS(id, type, material, trigger)                                                                                \
    "--- !u!65 &" id "\n" type "Collider:\n  m_GameObject: {fileID: 100}\n" material "  m_IsTrigger: " trigger "\n  m_Enabled: 1\n"
    put(root, "Assets/Crate.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n"
        "  - component: {fileID: 102}\n  - component: {fileID: 103}\n  - component: {fileID: 104}\n  m_Name: Crate\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
        ITS("102", "Box", "", "0") ITS("103", "Sphere", ICE, "0") ITS("104", "Capsule", ICE, "1"));
    put(root, "Assets/Crate.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000001\n");
    put(root, "Assets/Icy.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n"
        "  - component: {fileID: 102}\n  - component: {fileID: 103}\n  m_Name: Crate\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
        ITS("102", "Box", ICE, "0") ITS("103", "Sphere", ICE, "0"));
    put(root, "Assets/Icy.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000002\n");
#undef ITS
#undef ICE
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[4096];
    PURR_REQUIRE(bake_saying(assets, both, 2, &s, said, sizeof said));
    const char *crate = text_of(&s, "Assets/Crate.prefab");
    PURR_CHECK(has(crate, "    Box3D.Box;\n    Box3D.Capsule { friction = 0.05, sensor = true };\n    Box3D.CollisionFilter "));
    PURR_CHECK(has(crate, "    entity SphereCollider_1 // Crate's first SphereCollider\n"));
    PURR_CHECK(has(crate, "        Box3D.Part;\n        Box3D.Sphere { friction = 0.05 };\n"
                          "        Box3D.Mixing { friction = Box3D.Mix.Minimum };\n        Box3D.CollisionFilter "));
    PURR_CHECK(times(crate, "Box3D.Mixing") == 1);
    const char *icy = text_of(&s, "Assets/Icy.prefab");
    PURR_CHECK(has(icy, "    Box3D.Box { friction = 0.05 };\n    Box3D.Sphere { friction = 0.05 };\n"
                        "    Box3D.Mixing { friction = Box3D.Mix.Minimum };\n"));
    PURR_CHECK(lacks(icy, "Box3D.Part") && times(icy, "Box3D.Mixing") == 1);
    PURR_CHECK(lacks(said, "warning") && lacks(said, "error"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A collider that names no material has the project's Default Material, its friction and how it combines; one whose material
// isn't in the project has it too, and is said. A Default Material that isn't in the project is Unity's own default.
PURR_TEST(unity_own_physics_the_projects_default_material)
{
    static const char *const guids[] = {"7e570000000000000000000000000009", "7e5700000000000000000000000000ff"};
    for (int gone = 0; gone < 2; gone++) {
        char *root = scratch("default");
        char settings[512];
        snprintf(settings, sizeof settings, "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n--- !u!55 &1\nPhysicsManager:\n"
                                            "  m_Gravity: {x: 0, y: -9.81, z: 0}\n"
                                            "  m_DefaultMaterial: {fileID: 13400000, guid: %s, type: 2}\n", guids[gone]);
        put(root, "ProjectSettings/DynamicsManager.asset", settings);
        put(root, "Assets/Ice.physicMaterial", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!134 &13400000\nPhysicMaterial:\n"
                                               "  m_Name: Ice\n  dynamicFriction: 0.05\n  staticFriction: 0.05\n  bounciness: 0.5\n"
                                               "  frictionCombine: 2\n  bounceCombine: 0\n");
        put(root, "Assets/Ice.physicMaterial.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000009\n");
        put(root, "Assets/Crate.prefab",
            "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
            "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n"
            "  - component: {fileID: 102}\n  - component: {fileID: 103}\n  m_Name: Crate\n  m_IsActive: 1\n"
            "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
            "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
            "--- !u!65 &102\nBoxCollider:\n  m_GameObject: {fileID: 100}\n  m_IsTrigger: 0\n  m_Enabled: 1\n"
            "--- !u!135 &103\nSphereCollider:\n  m_GameObject: {fileID: 100}\n"
            "  m_Material: {fileID: 13400000, guid: 7e5700000000000000000000000000fe, type: 2}\n  m_IsTrigger: 0\n  m_Enabled: 1\n");
        put(root, "Assets/Crate.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000001\n");
        char *assets = path_join(root, "Assets");
        unity_sources s;
        static char said[4096];
        PURR_REQUIRE(bake_saying(assets, both, 2, &s, said, sizeof said));
        const char *crate = text_of(&s, "Assets/Crate.prefab");
        PURR_CHECK(has(crate, gone ? "    Box3D.Box;\n    Box3D.Sphere;\n"
                                   : "    Box3D.Box { friction = 0.05, bounce = 0.5 };\n    Box3D.Sphere { friction = 0.05, bounce = 0.5 };\n"
                                     "    Box3D.Mixing { friction = Box3D.Mix.Minimum };\n"));
        PURR_CHECK(times(crate, "Box3D.Mixing") == !gone);
        PURR_CHECK(times(said, "warning") == 1 && has(said, "a SphereCollider whose Physics Material isn't in the project"));
        unity_sources_free(&s);
        free(assets);
        free(root);
    }
}

// A setting that does nothing in the match is said where it's changed: one object's together, and a scene's objects that have
// the same ones once, with how many. Not on a collider that isn't there, or one that's Unity's own
PURR_TEST(unity_own_physics_settings_that_do_nothing)
{
    enum { CRATES = 40 };
    char *root = scratch("settings");
    static char scene[65536];
    int n = snprintf(scene, sizeof scene, "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n");
    for (int i = 0; i < CRATES + 4; i++) {
        const int id = (i + 1) * 100;
        char name[32];
        snprintf(name, sizeof name, i < CRATES ? "Crate%d" : i == CRATES ? "Lone" : i == CRATES + 1 ? "Plain" : i == CRATES + 2 ? "Off" : "Kept", i + 1);
        const int include = i < CRATES ? 8 : 0, exclude = i == CRATES + 1 ? 0 : 32;
        n += snprintf(scene + n, sizeof scene - (size_t)n,
                      "--- !u!1 &%d\nGameObject:\n  m_Component:\n  - component: {fileID: %d}\n  - component: {fileID: %d}\n%s"
                      "  m_Name: %s\n  m_IsActive: 1\n",
                      id, id + 1, id + 2, i == CRATES + 3 ? "  - component: {fileID: 4403}\n" : "", name);
        n += snprintf(scene + n, sizeof scene - (size_t)n,
                      "--- !u!4 &%d\nTransform:\n  m_GameObject: {fileID: %d}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
                      "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
                      "--- !u!65 &%d\nBoxCollider:\n  m_GameObject: {fileID: %d}\n"
                      "  m_IncludeLayers:\n    serializedVersion: 2\n    m_Bits: %d\n"
                      "  m_ExcludeLayers:\n    serializedVersion: 2\n    m_Bits: %d\n  m_IsTrigger: 0\n  m_Enabled: %d\n",
                      id + 1, id, id + 2, id, include, exclude, i != CRATES + 2);
    }
    snprintf(scene + n, sizeof scene - (size_t)n, "--- !u!114 &4403\nMonoBehaviour:\n  m_GameObject: {fileID: 4400}\n  m_Enabled: 1\n"
                                                  "  m_Script: {fileID: 11500000, guid: " PURR_UNITY_ONLY_PHYSICS_GUID ", type: 3}\n");
    put(root, "Assets/Yard.unity", scene);
    put(root, "Assets/Yard.unity.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000001\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Yard.unity: warning: Crate1 (\"Crate1\") and 39 more have a BoxCollider with Include Layers and "
                         "Exclude Layers set, which do nothing in the match. Set them to Nothing\n"));
    PURR_CHECK(has(said, "Assets/Yard.unity: warning: Lone (\"Lone\") has a BoxCollider with Exclude Layers set, which does "
                         "nothing in the match. Set it to Nothing\n"));
    PURR_CHECK(times(said, "warning") == 2);
    // ...and each of them in the editor's record of its own object
    PURR_CHECK(times(s.objects, "Include Layers and Exclude Layers set") == CRATES && times(s.objects, "with Exclude Layers set") == 1);
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A Rigidbody and a joint of Unity's own are Unity's physics', and the match has none of them: Joints.unity and
// Chain.prefab, whose bodies and joints are the package's (PurrRigidbody, PurrHingeJoint, PurrFixedJoint,
// PurrSpringJoint, PurrCharacterJoint, PurrConfigurableJoint), bake to bodies and joints; with every one made Unity's
// own (unity_twins.h) no joint is baked, no body but the scenery's, which has no Rigidbody, and nothing is said
PURR_TEST(unity_own_physics_unitys_own_bodies_and_joints_are_left_to_unity)
{
    static const char *const files[] = {"Joints.unity", "Chain.prefab"};
    for (int unitys = 0; unitys < 2; unitys++) {
        char *root = scratch(unitys ? "unitys" : "twins");
        int made = 0;
        for (int i = 0; i < 2; i++) {
            char from[512], to[512];
            snprintf(from, sizeof from, PROJECT "/Assets/Fixture/%s", files[i]);
            char *text = sys_read_file(from, NULL);
            PURR_REQUIRE(text != NULL);
            int changed = 0;
            char *as = unitys ? unity_as_unitys(text, &changed) : NULL;
            made += changed;
            snprintf(to, sizeof to, "Assets/%s", files[i]);
            put(root, to, as ? as : text);
            free(as);
            free(text);
            snprintf(from, sizeof from, PROJECT "/Assets/Fixture/%s.meta", files[i]);
            snprintf(to, sizeof to, "%s/Assets/%s.meta", root, files[i]);
            PURR_CHECK(sys_copy_file(from, to));
        }
        PURR_CHECK(unitys ? made > 20 : made == 0);
        char *assets = path_join(root, "Assets");
        unity_sources s;
        static char said[32768];
        PURR_REQUIRE(bake_saying(assets, both, 2, &s, said, sizeof said));
        const char *scene = text_of(&s, "Assets/Joints.unity"), *prefab = text_of(&s, "Assets/Chain.prefab");
        PURR_REQUIRE(scene != NULL);
        if (!unitys) {
            PURR_REQUIRE(prefab != NULL);
            PURR_CHECK(times(scene, "Box3D.Joint {") > 5 && has(prefab, "Box3D.Joint {") && has(prefab, "Box3D.Body"));
            PURR_CHECK(times(scene, "Box3D.Body") > times(scene, "Box3D.Body { type = Box3D.BodyType.Static }"));
        } else {
            // (a prefab with nothing of the match's is no source at all)
            PURR_CHECK(lacks(scene, "Joint {") && (!prefab || (lacks(prefab, "Box3D.Body") && lacks(prefab, "Joint {"))));
            PURR_CHECK(times(scene, "Box3D.Body") == times(scene, "Box3D.Body { type = Box3D.BodyType.Static }"));
            if (said[0]) printf("    said of Unity's own:\n%s\n", said);
            PURR_CHECK(!said[0]);
        }
        unity_sources_free(&s);
        free(assets);
        free(root);
    }
}
// Whether every joint's entity in `text` has a static body of its own, on the line before its Box3D.Joint
static bool each_joint_has_a_body(const char *text)
{
    static const char joint[] = "\n            Box3D.Joint {", body[] = "            Box3D.Body { type = Box3D.BodyType.Static";
    for (const char *at = text ? strstr(text, joint) : NULL; at; at = strstr(at + 1, joint)) {
        const char *line = at;
        while (line > text && line[-1] != '\n') line--;
        if (strncmp(line, body, sizeof body - 1) != 0) {
            printf("    a joint with no body of its own: %.120s\n", line);
            return false;
        }
    }
    return text != NULL;
}

// The joints of Joints.unity where the game's C# reads what a joint holds or sets what breaks it (its facts'
// "jointsMeasured", Lowerer.Unity.Physics.Joints.Code.cs): every joint measured, one that never breaks with no limits,
// one with a Break Force as it was; and where it connects joints elsewhere ("jointsReconnected"): a joint connected to
// a body has a static body of its own too, the world the code joins it to by connecting it to none. Each by itself
PURR_TEST(unity_own_physics_joints_the_code_measures_and_connects)
{
    char *root = scratch("joints");
    char *assets = path_join(root, "Assets");
    sys_mkdirs(assets);
    static const char *const kept[] = {"Joints.unity", "Joints.unity.meta", "Chain.prefab", "Chain.prefab.meta"};
    for (size_t i = 0; i < sizeof kept / sizeof kept[0]; i++) {
        char from[512], to[512];
        snprintf(from, sizeof from, PROJECT "/Assets/Fixture/%s", kept[i]);
        snprintf(to, sizeof to, "%s/Assets/%s", root, kept[i]);
        PURR_CHECK(sys_copy_file(from, to));
    }
#define JOINT_FACTS(more) "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": []" more "}\n"
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, JOINT_FACTS(", \"jointsMeasured\": true"));
    unity_sources s;
    static char said[16384];
    PURR_REQUIRE(bake_saying(assets, both, 2, &s, said, sizeof said));
    const char *joints = text_of(&s, "Assets/Joints.unity");
    PURR_CHECK(has(joints, "rotationB = quaternion(0, 0, 0.707106781, 0.707106781) };\n            Box3D.RevoluteJoint;\n"
                           "            Box3D.Measured { own = true };\n        }\n"));
    PURR_CHECK(has(joints, "        entity FixedJoint // WeldedTo's first FixedJoint\n        {\n"
                           "            Box3D.Joint { a = Welded, b = WeldedTo, anchorA = float3(1.5, 0, 0) };\n"
                           "            Box3D.WeldJoint;\n            Box3D.Measured { own = true };\n        }\n"));
    PURR_CHECK(has(joints, "maxMotorTorque = 100 };\n            Box3D.Measured { breakForce = 500, own = true };\n        }\n"));
    PURR_CHECK(times(joints, "Box3D.Measured") == times(joints, "Box3D.Joint {"));
    unity_sources_free(&s);
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, JOINT_FACTS(", \"jointsReconnected\": true"));
    PURR_REQUIRE(bake_saying(assets, both, 2, &s, said, sizeof said));
    joints = text_of(&s, "Assets/Joints.unity");
    PURR_CHECK(has(joints, "        entity FixedJoint // WeldedTo's first FixedJoint\n        {\n"
                           "            Box3D.Body { type = Box3D.BodyType.Static };\n"
                           "            Box3D.Joint { a = Welded, b = WeldedTo, anchorA = float3(1.5, 0, 0) };\n"
                           "            Box3D.WeldJoint;\n        }\n"));
    // The prefab's hinge, connected to Top, and its instance's, to Welded
    PURR_CHECK(has(text_of(&s, "Assets/Chain.prefab"), "            Box3D.Body { type = Box3D.BodyType.Static };\n"
                                                       "            Box3D.Joint { a = Top, b = Link, "));
    PURR_CHECK(has(joints, "            Box3D.Body { type = Box3D.BodyType.Static };\n            Box3D.Joint { a = Welded, b = Link, "));
    PURR_CHECK(times(joints, "Box3D.Measured") == 1); // Brittle's alone
    PURR_CHECK(each_joint_has_a_body(joints));
    unity_sources_free(&s);
    // ...and reads or sets a spring (jointsSprung): every hinge and SpringJoint carries Unity's numbers of its spring,
    // and the drive that pulls is still there; a hinge with no spring has one that doesn't, for the code to set
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, JOINT_FACTS(", \"jointsSprung\": true"));
    PURR_REQUIRE(bake_saying(assets, both, 2, &s, said, sizeof said));
    joints = text_of(&s, "Assets/Joints.unity");
    PURR_CHECK(has(joints, "            UnityJointSprung { use = true, spring = 100, damper = 5 };\n        }\n"));
    PURR_CHECK(has(joints, "            Box3D.JointDrive { stiffness = 100, damping = 5 };\n"));
    PURR_CHECK(has(joints, "            UnityJointSprung { use = true, spring = 200, damper = 5, tolerance = 0.025 };\n        }\n"));
    PURR_CHECK(has(joints, "            UnityJointSprung { use = true, spring = 200, damper = 5, minDistance = 0.5, maxDistance = 2, "
                           "tolerance = 0.025 };\n        }\n"));
    PURR_CHECK(has(joints, "            Box3D.JointDrive;\n            UnityJointSprung;\n        }\n")); // A hinge with no spring
    PURR_CHECK(times(joints, "Box3D.JointDrive") == times(joints, "UnityJointSprung"));
    PURR_CHECK(times(joints, "UnityJointSprung") == times(joints, "Box3D.RevoluteJoint") + times(joints, "Box3D.DistanceJoint"));
    PURR_CHECK(times(text_of(&s, "Assets/Chain.prefab"), "UnityJointSprung") == times(text_of(&s, "Assets/Chain.prefab"), "Box3D.RevoluteJoint"));
    PURR_CHECK(times(joints, "Box3D.Measured") == 1);
    unity_sources_free(&s);
#undef JOINT_FACTS
    free(assets);
    free(root);
}

// A prefab's joints to its own root (unity_doll.h): in its own text, which code spawns, the root is `this.root`, as it has no
// name there; in a scene that has the prefab it is the object's name. All four joints are in both, and so where the code
// connects joints elsewhere, each with a body of its own
PURR_TEST(unity_own_physics_joints_to_their_prefabs_root)
{
    char *root = scratch("doll");
    static const unity_doll doll = {PURR_RIGIDBODY_YAML, PURR_HINGE_JOINT_YAML, PURR_FIXED_JOINT_YAML, "m_ConnectedBody"};
    put(root, "Assets/Doll.prefab", doll_prefab(&doll));
    put(root, "Assets/Doll.prefab.meta", DOLL_META);
    put(root, "Assets/Shelf.unity", doll_scene);
    put(root, "Assets/Shelf.unity.meta", DOLL_SCENE_META);
    char *assets = path_join(root, "Assets");
    for (int reconnected = 0; reconnected < 2; reconnected++) {
        if (reconnected) {
            put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [], "
                                                                         "\"shapes\": [], \"enums\": [], \"jointsReconnected\": true}\n");
        }
        unity_sources s;
        static char said[8192];
        PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
        PURR_CHECK(lacks(said, "Joint"));
        const char *prefab = text_of(&s, "Assets/Doll.prefab"), *scene = text_of(&s, "Assets/Shelf.unity");
        PURR_CHECK(has(prefab, "Box3D.Joint { a = Head, b = this.root, anchorA = float3(0, 1, 0) };\n"));
        PURR_CHECK(has(prefab, "Box3D.Joint { a = this.root, b = Torso, anchorA = float3(0, -1, 0)"));
        PURR_CHECK(has(prefab, "Box3D.Joint { a = Torso, b = Torso.Arm, anchorA = float3(0, -1, 0)"));
        PURR_CHECK(has(prefab, "Box3D.Joint { a = this.root, b = Torso.Arm, anchorA = float3(0, -2, 0)"));
        PURR_CHECK(has(scene, "Box3D.Joint { a = Doll.Head, b = Doll, anchorA = float3(0, 1, 0) };\n"));
        PURR_CHECK(has(scene, "Box3D.Joint { a = Doll, b = Doll.Torso, anchorA = float3(0, -1, 0)"));
        PURR_CHECK(has(scene, "Box3D.Joint { a = Doll.Torso, b = Doll.Torso.Arm, anchorA = float3(0, -1, 0)"));
        PURR_CHECK(has(scene, "Box3D.Joint { a = Doll, b = Doll.Torso.Arm, anchorA = float3(0, -2, 0)"));
        PURR_CHECK(times(prefab, "Box3D.Joint {") == 4 && times(scene, "Box3D.Joint {") == 4);
        PURR_CHECK(!reconnected || (each_joint_has_a_body(prefab) && each_joint_has_a_body(scene)));
        unity_sources_free(&s);
    }
    free(assets);
    free(root);
}

// A prefab of one object with the simulated class Kicker, whose C# reads GetComponent<Rigidbody>() (its facts need a
// Box3D.Body, Lowerer.Unity.Physics.cs), and `more`: Unity's documents of its other components, 103 on
static void kicker_prefab(const char *root, const char *name, const char *guid, const char *components, const char *more)
{
    char file[512], text[4096];
    snprintf(text, sizeof text,
             "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n"
             "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n%s"
             "  m_Name: %s\n  m_IsActive: 1\n"
             "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
             "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n"
             "  m_Father: {fileID: 0}\n"
             "--- !u!114 &102\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
             "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000cafe, type: 3}\n%s",
             components, name, more);
    snprintf(file, sizeof file, "Assets/%s.prefab", name);
    put(root, file, text);
    snprintf(file, sizeof file, "Assets/%s.prefab.meta", name);
    snprintf(text, sizeof text, "fileFormatVersion: 2\nguid: %s\n", guid);
    put(root, file, text);
}

// A CharacterController's Physics Material is its capsule's, as a collider's is
PURR_TEST(unity_own_physics_a_character_controllers_material)
{
    char *root = scratch("slippery");
    put(root, "Assets/Ice.physicMaterial", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!134 &13400000\nPhysicMaterial:\n"
                                           "  m_Name: Ice\n  dynamicFriction: 0.05\n  staticFriction: 0.05\n  bounciness: 0.5\n"
                                           "  frictionCombine: 2\n  bounceCombine: 0\n");
    put(root, "Assets/Ice.physicMaterial.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000009\n");
    kicker_prefab(root, "Skater", "7e570000000000000000000000000001", "  - component: {fileID: 103}\n",
                  "--- !u!143 &103\nCharacterController:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                  "  m_Material: {fileID: 13400000, guid: 7e570000000000000000000000000009, type: 2}\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[4096];
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    const char *skater = text_of(&s, "Assets/Skater.prefab");
    PURR_CHECK(has(skater, "friction = 0.05, bounce = 0.5 }") && has(skater, "    Box3D.Mixing { friction = Box3D.Mix.Minimum };\n"));
    PURR_CHECK(lacks(said, "warning"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A prefab's copy whose collider's Material or Mesh is set to None has none, not its prefab's
PURR_TEST(unity_own_physics_a_copys_material_and_mesh_of_none)
{
    char *root = scratch("none");
    put(root, "Assets/Ice.physicMaterial", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!134 &13400000\nPhysicMaterial:\n"
                                           "  m_Name: Ice\n  dynamicFriction: 0.05\n  staticFriction: 0.05\n  bounciness: 0.5\n"
                                           "  frictionCombine: 0\n  bounceCombine: 0\n");
    put(root, "Assets/Ice.physicMaterial.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000009\n");
    kicker_prefab(root, "Rock", "7e570000000000000000000000000001", "  - component: {fileID: 103}\n  - component: {fileID: 104}\n",
                  "--- !u!135 &103\nSphereCollider:\n  m_GameObject: {fileID: 100}\n  m_IsTrigger: 0\n  m_Enabled: 1\n  m_Radius: 0.5\n"
                  "  m_Material: {fileID: 13400000, guid: 7e570000000000000000000000000009, type: 2}\n"
                  "--- !u!64 &104\nMeshCollider:\n  m_GameObject: {fileID: 100}\n  m_IsTrigger: 0\n  m_Enabled: 1\n  m_Convex: 0\n"
                  "  m_Mesh: {fileID: 4300000, guid: 7e5700000000000000000000000000ee, type: 3}\n");
#define ROCK "guid: 7e570000000000000000000000000001, type: 3}\n"
    put(root, "Assets/Level.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1001 &900\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
        "    - target: {fileID: 103, " ROCK "      propertyPath: m_Material\n      value: \n      objectReference: {fileID: 0}\n"
        "    - target: {fileID: 104, " ROCK "      propertyPath: m_Mesh\n      value: \n      objectReference: {fileID: 0}\n"
        "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, " ROCK);
    put(root, "Assets/Level.unity.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000002\n");
#undef ROCK
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[4096];
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(has(text_of(&s, "Assets/Rock.prefab"), "Box3D.Sphere { friction = 0.05, bounce = 0.5 };\n"));
    const char *level = text_of(&s, "Assets/Level.unity");
    PURR_CHECK(has(level, "Box3D.Sphere;\n") && lacks(level, "friction = 0.05"));
    PURR_CHECK(times(said, "a MeshCollider whose mesh ") == 1);
    PURR_CHECK(has(said, "Assets/Rock.prefab: warning: Rock (\"\") has a MeshCollider whose mesh "));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A simulated class whose C# reads its object's body (GetComponent<PurrRigidbody>()) needs the Box3D.Body the
// simulation makes of it: an object with a PurrRigidbody has it, one without is said with what to do, and so are one
// whose body UnityOnlyPhysics keeps Unity's own and one whose body is a Rigidbody of Unity's own
PURR_TEST(unity_own_physics_a_class_that_reads_its_rigidbody)
{
    char *root = scratch("needs");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Kicker\", \"class\": \"Game.Kicker\", "
        "\"file\": \"Assets/Scripts/Kicker.cs\", \"line\": 4, \"fields\": [], \"requires\": [\"Box3D.Body\"], "
        "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []}\n");
    put(root, "Assets/Scripts/Kicker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    static const char rigidbody[] = "--- !u!114 &103\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 2\n"
                                    "--- !u!135 &104\nSphereCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                                    "  m_Radius: 0.5\n  m_Center: {x: 0, y: 0, z: 0}\n";
    static const char two[] = "  - component: {fileID: 103}\n  - component: {fileID: 104}\n";
    kicker_prefab(root, "Kicked", "7e570000000000000000000000000001", two, rigidbody);
    kicker_prefab(root, "Bare", "7e570000000000000000000000000002", "", "");
    char kept[1024];
    snprintf(kept, sizeof kept, "%s--- !u!114 &105\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                                "  m_Script: {fileID: 11500000, guid: " PURR_UNITY_ONLY_PHYSICS_GUID ", type: 3}\n", rigidbody);
    kicker_prefab(root, "Kept", "7e570000000000000000000000000003",
                  "  - component: {fileID: 103}\n  - component: {fileID: 104}\n  - component: {fileID: 105}\n", kept);
    // (a Rigidbody of Unity's own is Unity's physics', and no body of the match's)
    kicker_prefab(root, "Unitys", "7e570000000000000000000000000004", two,
                  "--- !u!54 &103\nRigidbody:\n  m_GameObject: {fileID: 100}\n  m_Mass: 2\n"
                  "--- !u!135 &104\nSphereCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                  "  m_Radius: 0.5\n  m_Center: {x: 0, y: 0, z: 0}\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_CHECK(!bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "Kicked"));
    PURR_CHECK(has(said, "Assets/Bare.prefab: error: "));
    PURR_CHECK(has(said, " has Kicker, which needs a PurrRigidbody on the same object. Add a PurrRigidbody to it, or "
                         "open and save the prefab in Unity to add it\n"));
    PURR_CHECK(has(said, "Assets/Unitys.prefab: error: "));
    PURR_CHECK(has(said, " has Kicker, which needs a PurrRigidbody on the same object. The Rigidbody is Unity's own. To "
                         "convert it, right-click the object > PurrNet Cheetah > Make Bodies Simulated\n"));
    PURR_CHECK(has(said, "Assets/Kept.prefab: error: "));
    PURR_CHECK(has(said, " has Kicker, which needs a PurrRigidbody on the same object. UnityOnlyPhysics keeps its "
                         "physics Unity's own. Remove it from the object or the one above it\n"));
    PURR_CHECK(lacks(said, "Box3D.Body"));
    unity_sources_free(&s);
    // ...and the same project without the two: the class's object bakes with the body its code reads
    char *path = path_join(root, "Assets/Bare.prefab");
    sys_remove_tree(path);
    free(path);
    path = path_join(root, "Assets/Kept.prefab");
    sys_remove_tree(path);
    free(path);
    path = path_join(root, "Assets/Unitys.prefab");
    sys_remove_tree(path);
    free(path);
    PURR_CHECK(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "error"));
    PURR_CHECK(has(text_of(&s, "Assets/Kicked.prefab"), "    Box3D.Body { angularDamping = 0.05, mass = 2 };\n"
                                                        "    Box3D.Sphere;\n"));
    PURR_CHECK(lacks(text_of(&s, "Assets/Kicked.prefab"), "Target")); // Its code sends it nowhere
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A prefab of one object named `name` with a Transform and `more`, the documents of its other components (103 on),
// which `components` lists
static void unitys_prefab(const char *root, const char *name, const char *guid, const char *components, const char *more)
{
    char file[512], text[4096];
    snprintf(text, sizeof text,
             "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n"
             "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n%s"
             "  m_Name: %s\n  m_IsActive: 1\n"
             "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
             "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n"
             "  m_Father: {fileID: 0}\n%s",
             components, name, more);
    snprintf(file, sizeof file, "Assets/%s.prefab", name);
    put(root, file, text);
    snprintf(file, sizeof file, "Assets/%s.prefab.meta", name);
    snprintf(text, sizeof text, "fileFormatVersion: 2\nguid: %s\n", guid);
    put(root, file, text);
}

// An object under the car's (its Transform 101), `id` its number, at (x, y, z), scaled (1, tall, 1) and turned a quarter
// about its z, with `more`, its other components' documents
#define CORNER(id, name, place, tall, more)                                                                                  \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n  m_Name: " name "\n  m_IsActive: 1\n"  \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n"                                                       \
    "  m_LocalRotation: {x: 0, y: 0, z: 0.70710677, w: 0.70710677}\n  m_LocalPosition: " place "\n"                              \
    "  m_LocalScale: {x: 1, y: " tall ", z: 1}\n  m_Children: []\n  m_Father: {fileID: 101}\n" more
#define WHEEL(id, fields) "--- !u!114 &" #id "02\n" PURR_WHEEL_COLLIDER_YAML "  m_GameObject: {fileID: " #id "00}\n" fields

// A car: a PurrRigidbody with a box, and an object under it for each wheel. Its wheels are the package's Wheel, each a
// part of the car: its place on the car's body, its radius, travel and push sized by its object's scale up, and only what
// isn't what the package's starts as; its object's turn is none of the wheel's, as in Unity
PURR_TEST(unity_own_physics_wheels)
{
    char *root = scratch("wheels");
    static const char head[] = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 103}\n"
        "  - component: {fileID: 104}\n  m_Name: Car\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:\n  - {fileID: 2001}\n"
        "  - {fileID: 3001}\n  - {fileID: 4001}\n  - {fileID: 5001}\n  - {fileID: 6001}\n  m_Father: {fileID: 0}\n";
    static const char body[] = "--- !u!114 &103\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 1500\n"
        "--- !u!65 &104\nBoxCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Size: {x: 2, y: 1, z: 4}\n  m_Center: {x: 0, y: 0, z: 0}\n";
    static const char corners[] =
        // Every value its own, on an object twice as tall as it is wide
        CORNER(20, "Tuned", "{x: -1, y: 0.5, z: 1.5}", "2",
               WHEEL(20, "  m_Enabled: 1\n  m_Mass: 30\n  m_Radius: 0.375\n  m_WheelDampingRate: 0.5\n  m_SuspensionDistance: 0.125\n"
                         "  m_ForceAppPointDistance: 0.0625\n  m_Center: {x: 0, y: 0.25, z: 0}\n"
                         "  m_SuspensionSpring:\n    spring: 20000\n    damper: 3000\n    targetPosition: 0.25\n"
                         "  m_ForwardFriction:\n    m_ExtremumSlip: 0.4\n    m_ExtremumValue: 1\n    m_AsymptoteSlip: 0.8\n    m_AsymptoteValue: 0.5\n    m_Stiffness: 2\n"
                         "  m_SidewaysFriction:\n    m_ExtremumSlip: 0.2\n    m_ExtremumValue: 1\n    m_AsymptoteSlip: 0.5\n    m_AsymptoteValue: 0.75\n    m_Stiffness: 1\n"
                         "  m_ExcludeLayers:\n    m_Bits: 8\n  m_WheelMesh: {fileID: 0}\n"))
        // As one just added has them; off in the Inspector; and beside a collider of its own
        CORNER(30, "Plain", "{x: 1, y: 0.5, z: 1.5}", "1",
               WHEEL(30, "  m_Enabled: 1\n  m_Mass: 20\n  m_Radius: 0.5\n  m_WheelDampingRate: 0.25\n  m_SuspensionDistance: 0.3\n"
                         "  m_SuspensionSpring:\n    spring: 35000\n    damper: 4500\n    targetPosition: 0.5\n  m_ExcludeLayers:\n    m_Bits: 0\n"))
        // (its Wheel Mesh its own object, as the next one's is the car: neither can be moved as the wheel is)
        CORNER(40, "Off", "{x: -1, y: 0.5, z: -1.5}", "1", WHEEL(40, "  m_Enabled: 0\n  m_WheelMesh: {fileID: 4001}\n"))
        CORNER(50, "Guarded", "{x: 1, y: 0.5, z: -1.5}", "1", WHEEL(50, "  m_Enabled: 1\n  m_ExcludeLayers:\n    m_Bits: 4294967295\n  m_WheelMesh: {fileID: 101}\n")
               "--- !u!135 &5003\nSphereCollider:\n  m_GameObject: {fileID: 5000}\n  m_Enabled: 1\n  m_Radius: 0.5\n  m_Center: {x: 0, y: 0, z: 0}\n")
        // Unity's own, which the match hasn't
        CORNER(60, "Unitys", "{x: 0, y: 0, z: 0}", "1", "--- !u!146 &6002\nWheelCollider:\n  m_GameObject: {fileID: 6000}\n  m_Enabled: 1\n  m_Radius: 0.5\n");
    char text[16384];
    snprintf(text, sizeof text, "%s%s%s", head, body, corners);
    put(root, "Assets/Car.prefab", text);
    put(root, "Assets/Car.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000021\n");
    // ...and the same with no body, with Unity's own, and with one wheel on the body's own object
    snprintf(text, sizeof text, "%s%s", head, corners);
    put(root, "Assets/Bodiless.prefab", text);
    put(root, "Assets/Bodiless.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000022\n");
    snprintf(text, sizeof text, "%s%s%s", head, "--- !u!54 &103\nRigidbody:\n  m_GameObject: {fileID: 100}\n  m_Mass: 1500\n", corners);
    put(root, "Assets/Unitys.prefab", text);
    put(root, "Assets/Unitys.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000023\n");
    unitys_prefab(root, "Unicycle", "7e570000000000000000000000000024", "  - component: {fileID: 103}\n  - component: {fileID: 105}\n",
                  "--- !u!114 &103\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 80\n"
                  "--- !u!114 &105\n" PURR_WHEEL_COLLIDER_YAML "  m_GameObject: {fileID: 100}\n  m_Center: {x: 0, y: -0.5, z: 0}\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[16384];
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    const char *car = text_of(&s, "Assets/Car.prefab");
    PURR_CHECK(has(car, "        Box3D.Part;\n        Box3D.Wheel { center = float3(-1.5, 0.5, 1.5), radius = 0.75, mass = 30, dampingRate = 0.5, "
                        "suspensionDistance = 0.25, forceAppPointDistance = 0.125, spring = 20000, damper = 3000, targetPosition = 0.25, "
                        "forwardFriction = Box3D.WheelFriction { extremumSlip = 0.4, extremumValue = 1, asymptoteSlip = 0.8, asymptoteValue = 0.5, "
                        "stiffness = 2 }, mask = -9 };\n"));
    PURR_CHECK(has(car, "        Box3D.Part;\n        Box3D.Wheel { center = float3(1, 0.5, 1.5) };\n"));
    PURR_CHECK(has(car, "        Box3D.Part;\n        Box3D.Wheel { center = float3(-1, 0.5, -1.5), enabled = false };\n"));
    PURR_CHECK(has(car, "        Box3D.Part;\n        Box3D.Wheel { center = float3(1, 0.5, -1.5), mask = -4294967296 };\n"
                        "        Box3D.Sphere { offset = float3(1, 0.5, -1.5) };\n"));
    PURR_CHECK(times(car, "Box3D.Wheel {") == 4);
    PURR_CHECK(has(said, "Assets/Car.prefab: warning: "));
    PURR_CHECK(has(said, " has a WheelCollider of Unity's own, which isn't in the match, so nothing holds the body up there. "
                         "Convert it to a PurrWheelCollider (right-click the object > PurrNet Cheetah > Make Bodies Simulated), "
                         "or add UnityOnlyPhysics to keep Unity's physics\n"));
    PURR_CHECK(has(said, " has a PurrWheelCollider whose Wheel Mesh is the wheel's own object or one above it, so moving it would "
                         "move the wheel with it, and it's left where it is. Set Wheel Mesh to an object of its own, beside the "
                         "wheel's under the PurrRigidbody\n"));
    PURR_CHECK(times(said, "whose Wheel Mesh is the wheel's own object") == 4); // The car's two, and the bodiless one's
    const char *unicycle = text_of(&s, "Assets/Unicycle.prefab");
    PURR_CHECK(has(unicycle, "mass = 80 };\n    Box3D.Wheel { center = float3(0, -0.5, 0) };\n") && lacks(unicycle, "Box3D.Part"));
    // Nothing holds up what isn't there: each wheel is said, and is an entity all the same, which code can reach
    PURR_CHECK(has(said, "Assets/Bodiless.prefab: warning: "));
    PURR_CHECK(has(said, " has a PurrWheelCollider and no PurrRigidbody, so it holds nothing up and never touches the ground. Add a "
                         "PurrRigidbody to the car: this object, or one above it\n"));
    PURR_CHECK(times(said, "a PurrWheelCollider and no PurrRigidbody") == 4);
    const char *bodiless = text_of(&s, "Assets/Bodiless.prefab");
    PURR_CHECK(times(bodiless, "Box3D.Wheel {") == 3 && times(bodiless, "Box3D.Wheel;") == 1 && lacks(bodiless, "Box3D.Part"));
    PURR_CHECK(times(bodiless, "Box3D.Body {") == 1); // (the sphere, scenery)
    // A car whose Rigidbody is Unity's own is Unity's, wheels and all
    PURR_CHECK(lacks(said, "Assets/Unitys.prefab"));
    PURR_CHECK(!text_of(&s, "Assets/Unitys.prefab") || lacks(text_of(&s, "Assets/Unitys.prefab"), "Box3D."));
    unity_sources_free(&s);
    // In a game whose code sets a scale, what a wheel was sized by is kept, to size it again where it's spawned at another
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [], \"scalesSet\": true}\n");
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(has(text_of(&s, "Assets/Car.prefab"), "mask = -9 };\n        Box3D.MadeAt { scale = float3(1, 2, 1) };\n"));
    PURR_CHECK(times(text_of(&s, "Assets/Car.prefab"), "Box3D.MadeAt") == 5); // Each once: the car's box, and the four
    unity_sources_free(&s);
    // A class whose code reaches its object's wheel needs one there
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Kicker\", \"class\": \"Game.Kicker\", "
        "\"file\": \"Assets/Scripts/Kicker.cs\", \"line\": 4, \"fields\": [], \"requires\": [\"Box3D.Wheel\"], "
        "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []}\n");
    put(root, "Assets/Scripts/Kicker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    kicker_prefab(root, "Wheeled", "7e570000000000000000000000000025", "  - component: {fileID: 103}\n",
                  "--- !u!114 &103\n" PURR_WHEEL_COLLIDER_YAML "  m_GameObject: {fileID: 100}\n");
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    unity_sources_free(&s);
    kicker_prefab(root, "Bare", "7e570000000000000000000000000026", "", "");
    kicker_prefab(root, "Unconverted", "7e570000000000000000000000000027", "  - component: {fileID: 103}\n",
                  "--- !u!146 &103\nWheelCollider:\n  m_GameObject: {fileID: 100}\n");
    PURR_CHECK(!bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(has(said, " has Kicker, which needs a PurrWheelCollider on the same object. Add a PurrWheelCollider to it, or open and "
                         "save the prefab in Unity to add it\n"));
    PURR_CHECK(has(said, " has Kicker, which needs a PurrWheelCollider on the same object. Its WheelCollider is Unity's own. To convert "
                         "it, right-click the object > PurrNet Cheetah > Make Bodies Simulated\n"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A car driven by its pedals: a PurrCar beside the PurrRigidbody is the package's Car, only what isn't what the package's
// starts as written, and an instance's own settings over its prefab's
#define CAR_WHEEL(id, place) CORNER(id, "Wheel" #id, place, "1", WHEEL(id, "  m_Enabled: 1\n  m_Radius: 0.5\n"))
#define CAR(fields) "--- !u!114 &105\n" PURR_CAR_YAML "  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n" fields
#define CAR_BODY "--- !u!114 &103\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 1500\n"
#define CAR_WHEELS CAR_WHEEL(20, "{x: -1, y: 0, z: 1.5}") CAR_WHEEL(30, "{x: 1, y: 0, z: 1.5}")

// A prefab of a car with two wheels under it, and `more`, the documents of its own components
static void car_prefab(const char *root, const char *name, const char *guid, const char *more)
{
    char file[512], text[8192];
    snprintf(text, sizeof text,
             "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n"
             "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 103}\n"
             "  - component: {fileID: 105}\n  m_Name: %s\n  m_IsActive: 1\n"
             "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
             "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n"
             "  m_Children:\n  - {fileID: 2001}\n  - {fileID: 3001}\n  m_Father: {fileID: 0}\n%s" CAR_WHEELS,
             name, more);
    snprintf(file, sizeof file, "Assets/%s.prefab", name);
    put(root, file, text);
    snprintf(file, sizeof file, "Assets/%s.prefab.meta", name);
    snprintf(text, sizeof text, "fileFormatVersion: 2\nguid: %s\n", guid);
    put(root, file, text);
}

PURR_TEST(unity_own_physics_car)
{
    char *root = scratch("car");
    static const char listed[] = "  - component: {fileID: 103}\n  - component: {fileID: 105}\n";
    // As one just added has it, and with each its own
    car_prefab(root, "Plain", "7e570000000000000000000000000031",
                  CAR_BODY CAR("  m_Drive: 0\n  m_TopSpeed: 40\n  m_ReverseSpeed: 10\n  m_Acceleration: 6\n  m_BrakeForce: 9\n"
                               "  m_SteerAngle: 35\n  m_SteerAngleAtTopSpeed: 8\n  m_SteerSpeed: 120\n  m_AntiRoll: 0.5\n  m_Downforce: 0.3\n"));
    car_prefab(root, "Tuned", "7e570000000000000000000000000032",
                  CAR_BODY CAR("  m_Drive: 2\n  m_TopSpeed: 50\n  m_ReverseSpeed: 5\n  m_Acceleration: 8\n  m_BrakeForce: 12\n"
                               "  m_SteerAngle: 30\n  m_SteerAngleAtTopSpeed: 4\n  m_SteerSpeed: 90\n  m_AntiRoll: 1\n  m_Downforce: 0\n"));
    // With no wheels under it nothing drives, nor with no body of the match's
    unitys_prefab(root, "Wheelless", "7e570000000000000000000000000033", listed, CAR_BODY CAR(""));
    car_prefab(root, "Bodiless", "7e570000000000000000000000000034", CAR(""));
    put(root, "Assets/Fast.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1001 &900\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
        "    - target: {fileID: 105, guid: 7e570000000000000000000000000032, type: 3}\n"
        "      propertyPath: m_TopSpeed\n      value: 70\n      objectReference: {fileID: 0}\n"
        "    - target: {fileID: 105, guid: 7e570000000000000000000000000032, type: 3}\n"
        "      propertyPath: m_Drive\n      value: 1\n      objectReference: {fileID: 0}\n"
        "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: 7e570000000000000000000000000032, type: 3}\n");
    put(root, "Assets/Fast.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000035\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[16384];
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(has(text_of(&s, "Assets/Plain.prefab"), "mass = 1500 };\n    Box3D.Car;\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Tuned.prefab"),
                   "    Box3D.Car { drive = Box3D.CarDrive.All, topSpeed = 50, reverseSpeed = 5, acceleration = 8, brakeForce = 12, steerAngle = 30, "
                   "steerAngleAtTopSpeed = 4, steerSpeed = 90, antiRoll = 1, downforce = 0 };\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Fast.prefab"), "Box3D.Car { drive = Box3D.CarDrive.Front, topSpeed = 70, reverseSpeed = 5, "));
    PURR_CHECK(times(said, "a PurrCar") == 2);
    PURR_CHECK(has(said, "Assets/Wheelless.prefab: warning: "));
    PURR_CHECK(has(said, " has a PurrCar and no PurrWheelCollider under it, so nothing drives it. Add an object under it for each wheel, "
                         "with a PurrWheelCollider\n"));
    PURR_CHECK(has(said, " has a PurrCar and no PurrRigidbody on the same object, so nothing drives it. Add a PurrRigidbody to this "
                         "object, or move the PurrCar to the one that has it\n"));
    unity_sources_free(&s);
    // A class whose code reaches its object's car needs one there
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Kicker\", \"class\": \"Game.Kicker\", "
        "\"file\": \"Assets/Scripts/Kicker.cs\", \"line\": 4, \"fields\": [], \"requires\": [\"Box3D.Car\"], "
        "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []}\n");
    put(root, "Assets/Scripts/Kicker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    kicker_prefab(root, "Driven", "7e570000000000000000000000000036", listed, CAR_BODY CAR(""));
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    unity_sources_free(&s);
    kicker_prefab(root, "Bare", "7e570000000000000000000000000037", "", "");
    PURR_CHECK(!bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(has(said, " has Kicker, which needs a PurrCar on the same object. Add a PurrCar to it, or open and save the prefab in "
                         "Unity to add it\n"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

#define UNITYS_RIGIDBODY(kinematic) "--- !u!54 &103\nRigidbody:\n  m_GameObject: {fileID: 100}\n  m_Mass: 2\n  m_IsKinematic: " kinematic "\n"
#define UNITYS_BOX "--- !u!65 &104\nBoxCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n"
#define UNITYS_ENTITY "--- !u!114 &105\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: " PURR_UNITY_ENTITY_GUID ", type: 3}\n"
#define UNITYS_PURR_RIGIDBODY "--- !u!114 &106\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 2\n"

// A Rigidbody of Unity's own keeps its object's physics Unity's: the match has no body of it and none of its
// colliders. Nothing is said of one on an object the match doesn't place (debris a view makes), nor of a kinematic one
// on an entity (Unity's physics moves nothing there); a body Unity's physics moves on an entity the match places is
// said, and so is an object with both bodies, whose PurrRigidbody is left out
PURR_TEST(unity_own_physics_a_rigidbody_of_unitys_own)
{
    char *root = scratch("unitys-own");
    static const char two[] = "  - component: {fileID: 103}\n  - component: {fileID: 104}\n";
    static const char entity[] = "  - component: {fileID: 103}\n  - component: {fileID: 104}\n  - component: {fileID: 105}\n";
    static const char both[] = "  - component: {fileID: 103}\n  - component: {fileID: 104}\n  - component: {fileID: 106}\n";
    unitys_prefab(root, "Debris", "7e570000000000000000000000000011", two, UNITYS_RIGIDBODY("0") UNITYS_BOX);
    unitys_prefab(root, "Placed", "7e570000000000000000000000000012", entity, UNITYS_RIGIDBODY("0") UNITYS_BOX UNITYS_ENTITY);
    unitys_prefab(root, "Shown", "7e570000000000000000000000000013", entity, UNITYS_RIGIDBODY("1") UNITYS_BOX UNITYS_ENTITY);
    unitys_prefab(root, "Doubled", "7e570000000000000000000000000014", both, UNITYS_RIGIDBODY("0") UNITYS_BOX UNITYS_PURR_RIGIDBODY);
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "Debris") && lacks(said, "Shown") && lacks(said, "error"));
    PURR_CHECK(has(said, "Assets/Placed.prefab: warning: "));
    PURR_CHECK(has(said, " has a Rigidbody of Unity's own on a simulated object, so Unity and the match both move it. "
                         "Convert it to a PurrRigidbody (right-click the object > PurrNet Cheetah > Make Bodies "
                         "Simulated), or keep the Rigidbody for visuals only by making it Is Kinematic\n"));
    PURR_CHECK(has(said, "Assets/Doubled.prefab: warning: "));
    PURR_CHECK(has(said, " has a Rigidbody and a PurrRigidbody, so Unity's Rigidbody moves the object and the "
                         "PurrRigidbody is left out of the simulation. Remove the Rigidbody to simulate the body, or "
                         "the PurrRigidbody to keep Unity's physics\n"));
    PURR_CHECK(times(said, "warning: ") == 2);
    static const char *const files[] = {"Assets/Debris.prefab", "Assets/Placed.prefab", "Assets/Shown.prefab", "Assets/Doubled.prefab"};
    for (int i = 0; i < 4; i++) {
        // (a prefab with nothing of the match's is no source at all)
        const char *text = text_of(&s, files[i]);
        PURR_CHECK(!text || lacks(text, "Box3D."));
    }
    PURR_CHECK(text_of(&s, "Assets/Placed.prefab") != NULL && text_of(&s, "Assets/Shown.prefab") != NULL);
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// The package's PurrRigidbody (a MonoBehaviour of PURR_RIGIDBODY_GUID, its fields saved under the names Unity's
// Rigidbody saves its own) is the simulation's body as a Rigidbody is: the object of a class whose code reads its body
// has it, baked with its Mass, dampings, gravity, kinematic, center of mass and constraints; and a prefab with one and
// nothing else of the simulation's (no class, no collider Unity's own) is the simulation's for it
PURR_TEST(unity_own_physics_a_purr_rigidbody)
{
    char *root = scratch("purr-rigidbody");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Kicker\", \"class\": \"Game.Kicker\", "
        "\"file\": \"Assets/Scripts/Kicker.cs\", \"line\": 4, \"fields\": [], \"requires\": [\"Box3D.Body\"], "
        "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []}\n");
    put(root, "Assets/Scripts/Kicker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
#define PURR_BODY(id, fields)                                                                                          \
    "--- !u!114 &" #id "\nMonoBehaviour:\n  m_ObjectHideFlags: 0\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"      \
    "  m_EditorHideFlags: 0\n  m_Script: {fileID: 11500000, guid: " PURR_RIGIDBODY_GUID ", type: 3}\n  m_Name: \n"     \
    "  m_EditorClassIdentifier: \n" fields
    static const char body[] = PURR_BODY(103, "  m_Mass: 2\n  m_LinearDamping: 0.5\n  m_AngularDamping: 0.05\n"
                                              "  m_ImplicitCom: 1\n  m_CenterOfMass: {x: 0, y: 0, z: 0}\n  m_UseGravity: 0\n"
                                              "  m_IsKinematic: 0\n  m_CollisionDetection: 0\n  m_Constraints: 0\n")
                               "--- !u!135 &104\nSphereCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                               "  m_Radius: 0.5\n  m_Center: {x: 0, y: 0, z: 0}\n";
    static const char two[] = "  - component: {fileID: 103}\n  - component: {fileID: 104}\n";
    kicker_prefab(root, "Kicked", "7e570000000000000000000000000001", two, body);
    // Kinematic, its own center of mass, frozen about y (RigidbodyConstraints.FreezeRotationY, 32), continuous
    static const char held[] = PURR_BODY(103, "  m_Mass: 3\n  m_LinearDamping: 0\n  m_AngularDamping: 0\n  m_ImplicitCom: 0\n"
                                              "  m_CenterOfMass: {x: 0, y: -0.25, z: 0}\n  m_UseGravity: 1\n"
                                              "  m_IsKinematic: 1\n  m_CollisionDetection: 2\n  m_Constraints: 32\n")
                               "--- !u!65 &104\nBoxCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                               "  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n";
    kicker_prefab(root, "Held", "7e570000000000000000000000000002", two, held);
    // No class and no collider: the PurrRigidbody alone makes the prefab the simulation's
    put(root, "Assets/Lone.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 103}\n"
        "  m_Name: Lone\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n"
        "  m_Father: {fileID: 0}\n"
        PURR_BODY(103, "  m_Mass: 1\n  m_UseGravity: 1\n  m_IsKinematic: 1\n"));
    put(root, "Assets/Lone.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000003\n");
#undef PURR_BODY
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_CHECK(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "error") && lacks(said, "Kicked") && lacks(said, "Held"));
    PURR_CHECK(has(text_of(&s, "Assets/Kicked.prefab"), "    Box3D.Body { gravityScale = 0, linearDamping = 0.5, angularDamping = 0.05, mass = 2 };\n"
                                                        "    Box3D.Sphere;\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Held.prefab"), "    Box3D.Body { type = Box3D.BodyType.Kinematic, bullet = true, mass = 3, "
                                                      "automaticCenterOfMass = false, centerOfMass = float3(0, -0.25, 0) };\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Held.prefab"), "    Box3D.BodySettings { lockRotationY = true };\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Lone.prefab"), "    Box3D.Body { type = Box3D.BodyType.Kinematic, angularDamping = 0.05, mass = 1 };\n"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A simulated class whose C# moves its object's CharacterController (GetComponent<CharacterController>().Move) needs the
// Box3D.CharacterController the simulation makes of it, with the capsule and filter written beside it, said once: an
// object with one has them, a kinematic body sized by its Inspector and its scale, its settings where they aren't
// Unity's defaults; one without is said in Unity's words, and so is one UnityOnlyPhysics keeps Unity's own. One with a
// Rigidbody too is told the Rigidbody is left out. One unticked in the Inspector is off
PURR_TEST(unity_own_physics_a_class_that_moves_its_character)
{
    char *root = scratch("controller");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Walker\", \"class\": \"Game.Walker\", "
        "\"file\": \"Assets/Scripts/Walker.cs\", \"line\": 4, \"fields\": [], \"requires\": [\"Box3D.CharacterController\", "
        "\"Box3D.Capsule\", \"Box3D.CollisionFilter\"], \"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []}\n");
    put(root, "Assets/Scripts/Walker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    static const char controller[] = "--- !u!143 &103\nCharacterController:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                                     "  serializedVersion: 3\n  m_Height: 1.8\n  m_Radius: 0.4\n  m_SlopeLimit: 50\n"
                                     "  m_StepOffset: 0.4\n  m_SkinWidth: 0.08\n  m_MinMoveDistance: 0.001\n"
                                     "  m_Center: {x: 0, y: 0.9, z: 0}\n";
    kicker_prefab(root, "Walked", "7e570000000000000000000000000001", "  - component: {fileID: 103}\n", controller);
    kicker_prefab(root, "Bare", "7e570000000000000000000000000002", "", "");
    char more[1024];
    snprintf(more, sizeof more, "%s--- !u!114 &104\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                                "  m_Script: {fileID: 11500000, guid: " PURR_UNITY_ONLY_PHYSICS_GUID ", type: 3}\n", controller);
    kicker_prefab(root, "Kept", "7e570000000000000000000000000003", "  - component: {fileID: 103}\n  - component: {fileID: 104}\n", more);
    snprintf(more, sizeof more, "%s--- !u!114 &104\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 2\n", controller);
    kicker_prefab(root, "Both", "7e570000000000000000000000000004", "  - component: {fileID: 103}\n  - component: {fileID: 104}\n", more);
    kicker_prefab(root, "Unticked", "7e570000000000000000000000000005", "  - component: {fileID: 103}\n",
                  "--- !u!143 &103\nCharacterController:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 0\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_CHECK(!bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "Walked"));
    PURR_CHECK(has(said, "Assets/Bare.prefab: error: "));
    PURR_CHECK(has(said, " has Walker, which needs a CharacterController on the same object. Add a "
                         "CharacterController to it, or open and save the prefab in Unity to add it\n"));
    PURR_CHECK(has(said, "Assets/Kept.prefab: error: "));
    PURR_CHECK(has(said, " has Walker, which needs a CharacterController on the same object. UnityOnlyPhysics keeps "
                         "its physics Unity's own. Remove it from the object or the one above it\n"));
    PURR_CHECK(lacks(said, "Box3D."));
    PURR_CHECK(has(said, "Assets/Both.prefab: warning: "));
    PURR_CHECK(has(said, "a CharacterController and a PurrRigidbody, which both move the object, so the PurrRigidbody "
                         "is left out. Remove the PurrRigidbody"));
    unity_sources_free(&s);
    // ...and the same project without the two: the class's object bakes with the controller its code moves
    static const char *const gone[] = {"Assets/Bare.prefab", "Assets/Kept.prefab"};
    for (int i = 0; i < 2; i++) {
        char *path = path_join(root, gone[i]);
        sys_remove_tree(path);
        free(path);
    }
    PURR_CHECK(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "error"));
    static const char baked[] = "    Box3D.Body { type = Box3D.BodyType.Kinematic };\n"
                                "    Box3D.Capsule { radius = 0.4, height = 1.8, offset = float3(0, 0.9, 0) };\n"
                                "    Box3D.CharacterController { slopeLimit = 50, stepOffset = 0.4 };\n"
                                "    Box3D.Target;\n";
    PURR_CHECK(has(text_of(&s, "Assets/Walked.prefab"), baked));
    PURR_CHECK(has(text_of(&s, "Assets/Walked.prefab"), "    Box3D.CollisionFilter"));
    PURR_CHECK(has(text_of(&s, "Assets/Both.prefab"), baked)); // Its Rigidbody isn't its body
    PURR_CHECK(lacks(text_of(&s, "Assets/Both.prefab"), "mass"));
    PURR_CHECK(has(text_of(&s, "Assets/Unticked.prefab"), "    Box3D.Capsule;\n    Box3D.CharacterController { enabled = false };\n"));
    unity_sources_free(&s);
    // On an object of another size its capsule is that much larger, and the controller keeps what it was sized by, for
    // code that reads and sets its height as the object has it. A game that sets a scale sizes it again by that one
    char *file = path_join(root, "Assets/Walked.prefab");
    char *scaled = sys_read_file(file, NULL);
    char *scale = scaled ? strstr(scaled, "m_LocalScale: {x: 1, y: 1, z: 1}") : NULL;
    PURR_REQUIRE(scale);
    memcpy(scale, "m_LocalScale: {x: 1, y: 2, z: 3}", 32);
    put(root, "Assets/Walked.prefab", scaled);
    free(scaled);
    free(file);
    PURR_CHECK(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(has(text_of(&s, "Assets/Walked.prefab"),
                   "    Box3D.Capsule { radius = 1.2, height = 3.6, offset = float3(0, 1.8, 0) };\n"
                   "    Box3D.CharacterController { slopeLimit = 50, stepOffset = 0.4, scale = float3(1, 2, 3) };\n"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A simulated class whose C# asks whether its object has a PurrRigidbody (`TryGetComponent(out PurrRigidbody rb)`): one
// with a collider alone, or a CharacterController, is on a Body that isn't its own, and the bake says so beside it
// (Box3D.ColliderOnly). One with a PurrRigidbody, and one of a game whose code doesn't ask, has none
PURR_TEST(unity_own_physics_a_class_that_asks_for_its_rigidbody)
{
    char *root = scratch("asks");
    static const char *const facts[] = {"\"Box3D.ColliderOnly\"", ""};
    static const char collider[] = "--- !u!135 &104\nSphereCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                                   "  m_Radius: 0.5\n  m_Center: {x: 0, y: 0, z: 0}\n";
    static const char one[] = "  - component: {fileID: 104}\n", two[] = "  - component: {fileID: 103}\n  - component: {fileID: 104}\n";
    char with[1024];
    snprintf(with, sizeof with, "--- !u!114 &103\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 2\n%s", collider);
    kicker_prefab(root, "Kicked", "7e570000000000000000000000000001", two, with);
    kicker_prefab(root, "Wall", "7e570000000000000000000000000002", one, collider);
    kicker_prefab(root, "Walker", "7e570000000000000000000000000003", one,
                  "--- !u!143 &104\nCharacterController:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n");
    kicker_prefab(root, "Bare", "7e570000000000000000000000000004", "", "");
    put(root, "Assets/Scripts/Kicker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    for (int asks = 1; asks >= 0; asks--) {
        char text[1024];
        snprintf(text, sizeof text,
                 "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Kicker\", \"class\": \"Game.Kicker\", "
                 "\"file\": \"Assets/Scripts/Kicker.cs\", \"line\": 4, \"fields\": [], \"requires\": [%s], "
                 "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []}\n",
                 facts[1 - asks]);
        put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, text);
        PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
        PURR_CHECK(lacks(said, "error"));
        PURR_CHECK(has(text_of(&s, "Assets/Wall.prefab"), asks ? "    Box3D.Body { type = Box3D.BodyType.Static };\n    Box3D.ColliderOnly;\n"
                                                               : "    Box3D.Body { type = Box3D.BodyType.Static };\n    Box3D.Sphere"));
        PURR_CHECK(has(text_of(&s, "Assets/Walker.prefab"), asks ? "    Box3D.Body { type = Box3D.BodyType.Kinematic };\n    Box3D.ColliderOnly;\n"
                                                                 : "    Box3D.Body { type = Box3D.BodyType.Kinematic };\n    Box3D.Capsule"));
        PURR_CHECK(has(text_of(&s, "Assets/Kicked.prefab"), "    Box3D.Body {") && lacks(text_of(&s, "Assets/Kicked.prefab"), "ColliderOnly"));
        PURR_CHECK(lacks(text_of(&s, "Assets/Bare.prefab"), "Box3D."));
        unity_sources_free(&s);
    }
    free(assets);
    free(root);
}

// A CharacterJoint swinging 120 degrees each way, and a ConfigurableJoint with Angular Y Free and Z Limited to 30: Box3D's
// cone goes to 90 degrees (and the package refuses one past it, taking the joint away), so the first is a cone of 90,
// said, and the second, which Unity leaves free one way, has none; both are joined
PURR_TEST(unity_own_physics_joints_wide_cones)
{
    char *root = scratch("cones");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Kicker\", \"class\": \"Game.Kicker\", "
        "\"file\": \"Assets/Scripts/Kicker.cs\", \"line\": 4, \"fields\": [], \"requires\": [\"Box3D.Body\"], "
        "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []}\n");
    put(root, "Assets/Scripts/Kicker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    static const char joints[] = "--- !u!114 &103\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 1\n"
                                 "--- !u!135 &104\nSphereCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                                 "  m_Radius: 0.5\n  m_Center: {x: 0, y: 0, z: 0}\n"
                                 "--- !u!114 &105\n" PURR_CHARACTER_JOINT_YAML "  m_GameObject: {fileID: 100}\n  m_ConnectedBody: {fileID: 0}\n"
                                 "  m_Anchor: {x: 0, y: 0, z: 0}\n  m_Axis: {x: 1, y: 0, z: 0}\n  m_SwingAxis: {x: 0, y: 1, z: 0}\n"
                                 "  m_Swing1Limit:\n    limit: 120\n  m_Swing2Limit:\n    limit: 120\n"
                                 "--- !u!114 &106\n" PURR_CONFIGURABLE_JOINT_YAML "  m_GameObject: {fileID: 100}\n  m_ConnectedBody: {fileID: 0}\n"
                                 "  m_Anchor: {x: 0, y: 0, z: 0}\n  m_Axis: {x: 1, y: 0, z: 0}\n  m_SecondaryAxis: {x: 0, y: 1, z: 0}\n"
                                 "  m_XMotion: 0\n  m_YMotion: 0\n  m_ZMotion: 0\n  m_AngularXMotion: 0\n  m_AngularYMotion: 2\n"
                                 "  m_AngularZMotion: 1\n  m_AngularZLimit:\n    limit: 30\n  m_ConfiguredInWorldSpace: 1\n";
    kicker_prefab(root, "Wide", "7e570000000000000000000000000004",
                  "  - component: {fileID: 103}\n  - component: {fileID: 104}\n  - component: {fileID: 105}\n"
                  "  - component: {fileID: 106}\n", joints);
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    const char *wide = text_of(&s, "Assets/Wide.prefab");
    PURR_CHECK(has(wide, "    entity CharacterJoint // Wide's first CharacterJoint\n"));
    PURR_CHECK(has(wide, "        Box3D.SphericalJoint { enableConeLimit = true, coneAngle = 1.5707963, enableTwistLimit = true, "));
    PURR_CHECK(has(said, "has a PurrCharacterJoint with unsupported settings, so in the simulation: its swing is held "
                         "at 90 degrees. Change these, or add UnityOnlyPhysics to keep Unity's physics"));
    PURR_CHECK(has(wide, "    entity ConfigurableJoint // Wide's first ConfigurableJoint\n"));
    PURR_CHECK(has(wide, "        Box3D.SphericalJoint { enableTwistLimit = true };\n"));
    PURR_CHECK(has(said, "has a PurrConfigurableJoint with unsupported settings, so in the simulation: it swings up "
                         "to 180 degrees in every direction, not by separate Angular Y and Z Motion. Change these, or "
                         "add UnityOnlyPhysics to keep Unity's physics"));
    // Configured In World Space moves only the drives' targets, and it has none: nothing said of it
    PURR_CHECK(lacks(said, "Configured In World Space"));
    PURR_CHECK(lacks(said, "error"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A ConfigurableJoint with one motion that isn't Locked, on Y or Z as well as X: a slider along that axis (Box3D's
// prismatic joint slides along its frame's x) or a hinge about it (a revolute joint turns about its frame's z), as far
// as its Limit either way. Its Axis x and secondary y: Unity's joint axes are the object's
PURR_TEST(unity_own_physics_joints_configurable_one_axis)
{
    char *root = scratch("axes");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Kicker\", \"class\": \"Game.Kicker\", "
        "\"file\": \"Assets/Scripts/Kicker.cs\", \"line\": 4, \"fields\": [], \"requires\": [\"Box3D.Body\"], "
        "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []}\n");
    put(root, "Assets/Scripts/Kicker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
#define AXES_JOINT(id, motions, limits)                                                                                  \
    "--- !u!114 &" id "\n" PURR_CONFIGURABLE_JOINT_YAML "  m_GameObject: {fileID: 100}\n  m_ConnectedBody: {fileID: 0}\n"          \
    "  m_Anchor: {x: 0, y: 0, z: 0}\n  m_Axis: {x: 1, y: 0, z: 0}\n  m_SecondaryAxis: {x: 0, y: 1, z: 0}\n" motions limits
    static const char joints[] = "--- !u!114 &103\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 1\n"
                                 "--- !u!135 &104\nSphereCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                                 "  m_Radius: 0.5\n  m_Center: {x: 0, y: 0, z: 0}\n"
        // Y Motion Limited: a slider along Unity's y, half a meter either way
        AXES_JOINT("105", "  m_XMotion: 0\n  m_YMotion: 1\n  m_ZMotion: 0\n  m_AngularXMotion: 0\n  m_AngularYMotion: 0\n  m_AngularZMotion: 0\n",
                   "  m_LinearLimit:\n    limit: 0.5\n")
        // Z Motion Free: a slider along z
        AXES_JOINT("106", "  m_XMotion: 0\n  m_YMotion: 0\n  m_ZMotion: 2\n  m_AngularXMotion: 0\n  m_AngularYMotion: 0\n  m_AngularZMotion: 0\n", "")
        // Angular Y Limited: a hinge about y, 30 degrees either way
        AXES_JOINT("107", "  m_XMotion: 0\n  m_YMotion: 0\n  m_ZMotion: 0\n  m_AngularXMotion: 0\n  m_AngularYMotion: 1\n  m_AngularZMotion: 0\n",
                   "  m_AngularYLimit:\n    limit: 30\n")
        // Angular Z Free: a hinge about z
        AXES_JOINT("108", "  m_XMotion: 0\n  m_YMotion: 0\n  m_ZMotion: 0\n  m_AngularXMotion: 0\n  m_AngularYMotion: 0\n  m_AngularZMotion: 2\n", "")
        // X and Y Free: a plane, which no joint of the simulation's is
        AXES_JOINT("109", "  m_XMotion: 2\n  m_YMotion: 2\n  m_ZMotion: 0\n  m_AngularXMotion: 0\n  m_AngularYMotion: 0\n  m_AngularZMotion: 0\n", "");
#undef AXES_JOINT
    kicker_prefab(root, "Axes", "7e570000000000000000000000000006",
                  "  - component: {fileID: 103}\n  - component: {fileID: 104}\n  - component: {fileID: 105}\n"
                  "  - component: {fileID: 106}\n  - component: {fileID: 107}\n  - component: {fileID: 108}\n"
                  "  - component: {fileID: 109}\n",
                  joints);
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    const char *axes = text_of(&s, "Assets/Axes.prefab");
    // Box3D's x along Unity's y (its y along z, its z along x), and along z (its y along x, its z along y)
    static const char *const yzx = "rotationA = quaternion(0.5, 0.5, 0.5, 0.5), rotationB = quaternion(0.5, 0.5, 0.5, 0.5) };\n";
    static const char *const zxy = "rotationA = quaternion(-0.5, -0.5, -0.5, 0.5), rotationB = quaternion(-0.5, -0.5, -0.5, 0.5) };\n";
    char want[512];
    snprintf(want, sizeof want, "%s        Box3D.PrismaticJoint { enableLimit = true, lowerTranslation = -0.5, upperTranslation = 0.5 };\n", yzx);
    PURR_CHECK(has(axes, want));
    snprintf(want, sizeof want, "%s        Box3D.PrismaticJoint;\n", zxy);
    PURR_CHECK(has(axes, want));
    // Box3D's z along Unity's y, and along z (the frame Unity's own)
    snprintf(want, sizeof want, "%s        Box3D.RevoluteJoint { enableLimit = true, lowerAngle = -0.523598776, upperAngle = 0.523598776 };\n", zxy);
    PURR_CHECK(has(axes, want));
    PURR_CHECK(has(axes, "        Box3D.Joint { a = this, b = this.root };\n        Box3D.RevoluteJoint;\n"));
    PURR_CHECK(times(axes, "Box3D.Joint {") == 4);
    PURR_CHECK(has(said, "has a PurrConfigurableJoint with unsupported motions (X Free, Y Free, Z Locked, Angular X "
                         "Locked, Angular Y Locked, Angular Z Locked), so it isn't joined. Use a weld (all Locked), "
                         "hinge (all Locked but one angular), ball joint (linear Locked), slider (all Locked but one "
                         "linear), rope (linear Limited, angular Free) or all Free, or add UnityOnlyPhysics to keep "
                         "Unity's physics"));
    PURR_CHECK(lacks(said, "error"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A hinge's Use Acceleration makes its spring (and not its motor) a stiffness of acceleration, the drive's too. Nothing
// said of it. A game whose code reaches a spring (jointsSprung) has the hinge carry it as Unity has it
PURR_TEST(unity_own_physics_joints_accelerated_springs)
{
    char *root = scratch("accelerated");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Kicker\", \"class\": \"Game.Kicker\", "
        "\"file\": \"Assets/Scripts/Kicker.cs\", \"line\": 4, \"fields\": [], \"requires\": [\"Box3D.Body\"], "
        "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": [], \"jointsSprung\": true}\n");
    put(root, "Assets/Scripts/Kicker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    static const char joints[] = "--- !u!114 &103\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 3\n"
                                 "--- !u!135 &104\nSphereCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                                 "  m_Radius: 0.5\n  m_Center: {x: 0, y: 0, z: 0}\n"
                                 "--- !u!114 &105\n" PURR_HINGE_JOINT_YAML "  m_GameObject: {fileID: 100}\n  m_ConnectedBody: {fileID: 0}\n"
                                 "  m_Anchor: {x: 0, y: 0, z: 0}\n  m_Axis: {x: 0, y: 1, z: 0}\n  m_UseSpring: 1\n"
                                 "  m_Spring:\n    spring: 120\n    damper: 18\n    targetPosition: 0\n  m_UseAcceleration: 1\n"
                                 "--- !u!114 &106\n" PURR_HINGE_JOINT_YAML "  m_GameObject: {fileID: 100}\n  m_ConnectedBody: {fileID: 0}\n"
                                 "  m_Anchor: {x: 0, y: 0, z: 0}\n  m_Axis: {x: 1, y: 0, z: 0}\n  m_UseMotor: 1\n"
                                 "  m_Motor:\n    targetVelocity: 90\n    force: 10\n    freeSpin: 0\n  m_UseAcceleration: 1\n";
    kicker_prefab(root, "Sprung", "7e570000000000000000000000000005",
                  "  - component: {fileID: 103}\n  - component: {fileID: 104}\n  - component: {fileID: 105}\n"
                  "  - component: {fileID: 106}\n", joints);
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    const char *sprung = text_of(&s, "Assets/Sprung.prefab");
    PURR_CHECK(has(sprung, "Box3D.RevoluteJoint;\n        Box3D.JointDrive { stiffness = 120, damping = 18, acceleration = true };\n"));
    PURR_CHECK(has(sprung, "UnityJointSprung { use = true, spring = 120, damper = 18, acceleration = true };\n"));
    // Its motor pushes by force either way
    PURR_CHECK(has(sprung, "Box3D.RevoluteJoint { enableMotor = true, motorSpeed = 1.57079633, maxMotorTorque = 10 };\n"));
    PURR_CHECK(has(sprung, "UnityJointSprung { acceleration = true };\n"));
    PURR_CHECK(lacks(said, "Use Acceleration"));
    PURR_CHECK(lacks(said, "error"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A hinge's motor of an infinite force and a speed past what Box3D's motor takes, and a SpringJoint whose spring and
// Max Distance are infinities, as Unity saves them: each number of the package's joints 1e12, the most it takes (it
// takes a joint away past that), and the spring's own, where the code reaches a spring, the largest float, as the code
// holds an infinity it's given
PURR_TEST(unity_own_physics_joints_past_what_the_package_takes)
{
    char *root = scratch("most");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Kicker\", \"class\": \"Game.Kicker\", "
        "\"file\": \"Assets/Scripts/Kicker.cs\", \"line\": 4, \"fields\": [], \"requires\": [\"Box3D.Body\"], "
        "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": [], \"jointsSprung\": true}\n");
    put(root, "Assets/Scripts/Kicker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    static const char joints[] = "--- !u!114 &103\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 3\n"
                                 "--- !u!135 &104\nSphereCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                                 "  m_Radius: 0.5\n  m_Center: {x: 0, y: 0, z: 0}\n"
                                 "--- !u!114 &105\n" PURR_HINGE_JOINT_YAML "  m_GameObject: {fileID: 100}\n  m_ConnectedBody: {fileID: 0}\n"
                                 "  m_Anchor: {x: 0, y: 0, z: 0}\n  m_Axis: {x: 1, y: 0, z: 0}\n  m_UseMotor: 1\n"
                                 "  m_Motor:\n    targetVelocity: 1e30\n    force: Infinity\n    freeSpin: 0\n"
                                 "--- !u!114 &106\n" PURR_SPRING_JOINT_YAML "  m_GameObject: {fileID: 100}\n  m_ConnectedBody: {fileID: 0}\n"
                                 "  m_Anchor: {x: 0, y: 0, z: 0}\n  m_AutoConfigureConnectedAnchor: 1\n"
                                 "  m_ConnectedAnchor: {x: 0, y: 0, z: 0}\n  m_Spring: Infinity\n  m_Damper: 5\n"
                                 "  m_MinDistance: 0\n  m_MaxDistance: Infinity\n  m_Tolerance: 0.025\n";
    kicker_prefab(root, "Most", "7e570000000000000000000000000006",
                  "  - component: {fileID: 103}\n  - component: {fileID: 104}\n  - component: {fileID: 105}\n"
                  "  - component: {fileID: 106}\n", joints);
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    const char *most = text_of(&s, "Assets/Most.prefab");
    PURR_CHECK(has(most, "Box3D.RevoluteJoint { enableMotor = true, motorSpeed = 1e+12, maxMotorTorque = 1e+12 };\n"));
    PURR_CHECK(has(most, "Box3D.DistanceJoint { length = 1e+12, "));
    PURR_CHECK(has(most, "Box3D.JointDrive { stiffness = 1e+12, damping = 5 };\n"));
    PURR_CHECK(has(most, "UnityJointSprung { use = true, spring = 3.40282347e+38, damper = 5, maxDistance = 3.40282347e+38, "));
    PURR_CHECK(lacks(said, "error"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A simulated class whose C# sends its object's Rigidbody to a place over a step (MovePosition) needs the Box3D.Target
// the package takes it there by: the bake writes it after the body, and its constraints, on each object of the class
// that has a Rigidbody. One with none is said once, for the Rigidbody, which the class needs too: not for the Target
PURR_TEST(unity_own_physics_a_class_that_sends_its_rigidbody)
{
    char *root = scratch("sends");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Lift\", \"class\": \"Game.Lift\", "
        "\"file\": \"Assets/Scripts/Lift.cs\", \"line\": 4, \"fields\": [], \"requires\": [\"Box3D.Body\", \"Box3D.Target\"], "
        "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []}\n");
    put(root, "Assets/Scripts/Lift.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    static const char kinematic[] = "--- !u!114 &103\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 1\n  m_IsKinematic: 1\n"
                                    "  m_Constraints: 112\n"
                                    "--- !u!65 &104\nBoxCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                                    "  m_Size: {x: 4, y: 0.2, z: 4}\n  m_Center: {x: 0, y: 0, z: 0}\n";
    kicker_prefab(root, "Platform", "7e570000000000000000000000000001", "  - component: {fileID: 103}\n  - component: {fileID: 104}\n",
                  kinematic);
    kicker_prefab(root, "Bare", "7e570000000000000000000000000002", "", "");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_CHECK(!bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "Platform"));
    PURR_CHECK(has(said, "Assets/Bare.prefab: error: "));
    PURR_CHECK(has(said, " has Lift, which needs a PurrRigidbody on the same object. Add a PurrRigidbody to it, or "
                         "open and save the prefab in Unity to add it\n"));
    PURR_CHECK(lacks(said, "Target"));
    unity_sources_free(&s);
    // ...and without the bare one: the platform bakes with its Target
    char *path = path_join(root, "Assets/Bare.prefab");
    sys_remove_tree(path);
    free(path);
    PURR_CHECK(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "error"));
    const char *platform = text_of(&s, "Assets/Platform.prefab");
    if (!has(platform, "    Box3D.BodySettings { lockRotationX = true, lockRotationY = true, lockRotationZ = true };\n"
                       "    Box3D.Target;\n    Box3D.Box"))
        printf("    the platform baked as:\n%s\n", platform ? platform : "(nothing)");
    PURR_CHECK(has(platform, "    Box3D.Body { type = Box3D.BodyType.Kinematic, angularDamping = 0.05, mass = 1 };\n"
                             "    Box3D.BodySettings { lockRotationX = true, lockRotationY = true, lockRotationZ = true };\n"
                             "    Box3D.Target;\n    Box3D.Box"));
    unity_sources_free(&s);
    // ...and where any code sends another object's body, or sets its constraints (the facts' "sendsEveryBody" and
    // "locksEveryBody"): every Rigidbody's object has them, one of a class that needs neither too, and scenery neither
    static const char *const facts[] = {"", ", \"sendsEveryBody\": true", ", \"locksEveryBody\": true"};
    static const char *const kept[] = {"mass = 1 };\n    Box3D.Box", "mass = 1 };\n    Box3D.Target;\n    Box3D.Box",
                                       "mass = 1 };\n    Box3D.BodySettings;\n    Box3D.Box"};
    static const char loose[] = "--- !u!114 &103\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 1\n"
                                "--- !u!65 &104\nBoxCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                                "  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n";
    kicker_prefab(root, "Loose", "7e570000000000000000000000000003", "  - component: {fileID: 103}\n  - component: {fileID: 104}\n",
                  loose);
    kicker_prefab(root, "Wall", "7e570000000000000000000000000004", "  - component: {fileID: 104}\n", strstr(loose, "--- !u!65"));
    for (int i = 0; i < 3; i++) {
        char json[512];
        snprintf(json, sizeof json, "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Lift\", \"class\": \"Game.Lift\", "
                                    "\"file\": \"Assets/Scripts/Lift.cs\", \"line\": 4, \"fields\": [], \"requires\": [], "
                                    "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []%s}\n", facts[i]);
        path = path_join(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX);
        sys_remove_tree(path);
        free(path);
        put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, json);
        PURR_CHECK(bake_saying(assets, box3d, 1, &s, said, sizeof said));
        const char *baked = text_of(&s, "Assets/Loose.prefab");
        if (!has(baked, kept[i])) printf("    the loose one baked as:\n%s\n", baked ? baked : "(nothing)");
        PURR_CHECK(has(baked, kept[i]));
        PURR_CHECK(lacks(text_of(&s, "Assets/Wall.prefab"), "Box3D.Target") && lacks(text_of(&s, "Assets/Wall.prefab"), "BodySettings"));
        unity_sources_free(&s);
    }
    free(assets);
    free(root);
}

// A simulated class whose C# reads or sets its Rigidbody's constraints (Lowerer.Unity.Physics.Constraints.cs) needs the
// Box3D.BodySettings its locks are kept in: each object of it has one after its body, with the Inspector's locks, and
// with none where the Inspector froze nothing; nothing is said of it, as there is nothing in Unity to add
PURR_TEST(unity_own_physics_a_class_that_sets_its_constraints)
{
    char *root = scratch("constrains");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Freezer\", \"class\": \"Game.Freezer\", "
        "\"file\": \"Assets/Scripts/Freezer.cs\", \"line\": 4, \"fields\": [], \"requires\": [\"Box3D.Body\", \"Box3D.BodySettings\"], "
        "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []}\n");
    put(root, "Assets/Scripts/Freezer.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    static const char loose[] = "--- !u!114 &103\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 1\n  m_Constraints: 0\n"
                                "--- !u!65 &104\nBoxCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                                "  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n";
    static const char locked[] = "--- !u!114 &103\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 1\n  m_Constraints: 4\n"
                                 "--- !u!65 &104\nBoxCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                                 "  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n";
    const char *components = "  - component: {fileID: 103}\n  - component: {fileID: 104}\n";
    kicker_prefab(root, "Loose", "7e570000000000000000000000000001", components, loose);
    kicker_prefab(root, "Locked", "7e570000000000000000000000000002", components, locked);
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_CHECK(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "BodySettings"));
    const char *loosed = text_of(&s, "Assets/Loose.prefab");
    const char *lock = text_of(&s, "Assets/Locked.prefab");
    if (!has(loosed, "    Box3D.BodySettings;\n    Box3D.Box") || !has(lock, "    Box3D.BodySettings { lockPositionY = true };\n    Box3D.Box"))
        printf("    Loose baked as:\n%s\n    Locked baked as:\n%s\n", loosed ? loosed : "(nothing)", lock ? lock : "(nothing)");
    PURR_CHECK(has(loosed, "    Box3D.Body { angularDamping = 0.05, mass = 1 };\n    Box3D.BodySettings;\n    Box3D.Box"));
    PURR_CHECK(has(lock, "    Box3D.Body { angularDamping = 0.05, mass = 1 };\n    Box3D.BodySettings { lockPositionY = true };\n    Box3D.Box"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// Unity's layers that the game's simulated C# names, by hand: Game's facts
// name Ghost, "Ignore Raycast" and Nowhere, read objects' layers and the matrix, and give Unit a LayerMask field; Other's
// name Ghost again, which is one layer. The project's Tags and Layers has Ghost at 8 (its empty lines are layers with no
// name, which keep the numbers after them), and its matrix has Default and Ghost not meet. So Ghost is 8 and its bit,
// "Ignore Raycast" Unity's 2, and Nowhere -1 and no bit, which is said; an object on a layer other than Default has
// UnityEngine.Layer with it (Haunt on 8, Roof on 31) and one on Default none (Floor); each one's colliders are on its
// layer, each meeting what its row of the matrix meets; and a LayerMask's bits are the int of Unity's m_Bits (bit 31 is
// int's least, every bit -1). Without Tags and Layers, Unity's own names: Ghost is none of them
static bool says(const char *said, const char *expected);
PURR_TEST(unity_own_physics_layers_named_in_code)
{
    char *root = scratch("layers");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.85f2\n");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\",\n"
        "  \"identities\": [{ \"name\": \"Unit\", \"class\": \"Unit\", \"file\": \"Assets/Scripts/Unit.cs\", \"line\": 4, \"transform\": true,\n"
        "    \"fields\": [{ \"name\": \"ground\", \"key\": \"ground\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0 }],\n"
        "    \"requires\": [], \"methods\": [], \"commands\": [] }],\n"
        "  \"shapes\": [{ \"form\": \"layers\", \"type\": \"int\", \"cs\": \"UnityEngine.LayerMask\" }],\n"
        "  \"enums\": [],\n"
        "  \"layers\": [\n"
        "    { \"layer\": \"Ghost\", \"name\": \"Ghost\" },\n"
        "    { \"layer\": \"Ignore Raycast\", \"name\": \"Ignore_0020Raycast\" },\n"
        "    { \"layer\": \"Nowhere\", \"name\": \"Nowhere\" }\n"
        "  ],\n"
        "  \"objectLayers\": true,\n"
        "  \"layerMatrix\": true }\n");
    put(root, UNITY_CSHARP_FOLDER "Other" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Other\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"layers\": [{ \"layer\": \"Ghost\", \"name\": \"Ghost\" }] }\n");
    put(root, "Assets/Scripts/Unit.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    put(root, "ProjectSettings/TagManager.asset",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!78 &1\nTagManager:\n  serializedVersion: 2\n  tags: []\n  layers:\n"
        "  - Default\n  - TransparentFX\n  - Ignore Raycast\n  - \n  - Water\n  - UI\n  - \n  - \n  - Ghost\n"
        "  - \n  - \n  - \n  - \n  - \n  - \n  - \n  - \n  - \n  - \n  - \n  - \n  - \n  - \n  - \n  - \n  - \n  - \n"
        "  - \n  - \n  - \n  - \n  - \n"
        "  m_SortingLayers:\n  - name: Default\n    uniqueID: 0\n    locked: 0\n");
    const layer_matrix matrix = matrix_without_0_and_8();
    char dynamics[512];
    snprintf(dynamics, sizeof dynamics, "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n--- !u!55 &1\nPhysicsManager:\n"
                                        "  m_ObjectHideFlags: 0\n  m_LayerCollisionMatrix: %s\n", matrix.digits);
    put(root, "ProjectSettings/DynamicsManager.asset", dynamics);
#define A_UNIT(id, name, layer, bits, children, father) \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n" \
    "  - component: {fileID: " #id "02}\n  - component: {fileID: " #id "03}\n" \
    "  m_Layer: " layer "\n  m_Name: " name "\n  m_IsActive: 1\n" \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:" children "\n" \
    "  m_Father: {fileID: " father "}\n" \
    "--- !u!114 &" #id "02\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
    "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000cafe, type: 3}\n" \
    "  ground:\n    serializedVersion: 2\n    m_Bits: " bits "\n" \
    "--- !u!135 &" #id "03\nSphereCollider:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
    "  m_Radius: 0.5\n  m_Center: {x: 0, y: 0, z: 0}\n"
    put(root, "Assets/Haunt.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_UNIT(1, "Haunt", "8", "2147483648", "\n  - {fileID: 201}\n  - {fileID: 301}", "0")
        A_UNIT(2, "Floor", "0", "257", " []", "101")
        A_UNIT(3, "Roof", "31", "4294967295", " []", "101"));
#undef A_UNIT
    put(root, "Assets/Haunt.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000001\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[4096];
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
#define NOWHERE "ProjectSettings/TagManager.asset: warning: simulated code uses the layer \"Nowhere\", which isn't " \
                "in the project. Add it in Project Settings > Tags and Layers, or fix the name in " \
                "LayerMask.NameToLayer or GetMask\n"
    PURR_CHECK(says(said, NOWHERE));
    static const char *const ROWS =
        "    const int[32] COLLIDES = [0xFFFFFEFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, "
        "0xFFFFFFFF, 0xFFFFFFFE, 0xFFFFFFFF";
    const char *all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(has(all, "namespace UnityEngine.Layers\n{\n    const int Ghost = 8;\n    const int Ignore_0020Raycast = 2;\n"
                        "    const int Nowhere = -1;\n}\n"));
    PURR_CHECK(has(all, "namespace UnityEngine.LayerMasks\n{\n    const int Ghost = 0x100;\n    const int Ignore_0020Raycast = 0x4;\n"
                        "    const int Nowhere = 0x0;\n}\n"));
    PURR_CHECK(has(all, "namespace UnityEngine\n{\n    component Layer\n    {\n        int value;\n    }\n}\n"));
    PURR_CHECK(has(all, ROWS));
    const char *haunt = text_of(&s, "Assets/Haunt.prefab");
    PURR_CHECK(has(haunt, "prefab Haunt\n{\n    UnityEngine.Source { asset = 0, node = 0 };\n    UnityEngine.Layer { value = 8 };\n"));
    PURR_CHECK(has(haunt, "Unit { ground = 0x80000000 };\n"));
    PURR_CHECK(has(haunt, "    Box3D.CollisionFilter { category = 256, mask = 0x1FFFFFFFE };\n"));
    PURR_CHECK(has(haunt, "    entity Floor // Floor\n    {\n        UnityEngine.Source { asset = 0, node = 1 };\n        offered Transform"));
    PURR_CHECK(has(haunt, "Unit { ground = 257 };\n"));
    PURR_CHECK(has(haunt, "        Box3D.CollisionFilter { category = 1, mask = 0x1FFFFFEFF };\n"));
    PURR_CHECK(has(haunt, "    entity Roof // Roof\n    {\n        UnityEngine.Source { asset = 0, node = 2 };\n"
                          "        UnityEngine.Layer { value = 31 };\n"));
    PURR_CHECK(has(haunt, "Unit { ground = -1 };\n"));
    PURR_CHECK(has(haunt, "        Box3D.CollisionFilter { category = 2147483648, mask = 0x1FFFFFFFF };\n"));
    unity_sources_free(&s);
    // Without the project's Tags and Layers: Unity's own names, so "Ignore Raycast" is 2 still and Ghost no layer
    char *tags = path_join(root, "ProjectSettings/TagManager.asset");
    sys_remove_tree(tags);
    free(tags);
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(has(said, "uses the layer \"Ghost\",") && has(said, "uses the layer \"Nowhere\","));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(has(all, "    const int Ghost = -1;\n    const int Ignore_0020Raycast = 2;\n"));
    unity_sources_free(&s);
#undef NOWHERE
    free(assets);
    free(root);
}

// Physics' settings, its Layer Collision Matrix's line `line` (with its line's end; "" for none)
static void physics_matrix_put(const char *root, const char *line)
{
    char text[1024];
    snprintf(text, sizeof text, "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n--- !u!55 &1\nPhysicsManager:\n"
                                "  m_ObjectHideFlags: 0\n%s  m_SimulationMode: 0\n", line);
    put(root, "ProjectSettings/DynamicsManager.asset", text);
}

// The Layer Collision Matrix's line as each editor writes it: 6000.0 and 6000.3 the rows' 256 digits alone, 6000.6 and
// 7000.0 with a `u` after them (an array of uints). Both are the same matrix, to its last row and bit. A line
// that is anything else is no matrix, which is said once, however many colliders ask for it (Haunt has two and Floor
// one) and with the code reading it too, and every layer then meets every other. So it does with nothing after the
// line's key, with no line and with no file, which are Unity's default and nothing to say
PURR_TEST(unity_own_physics_layer_matrix_as_each_editor_writes_it)
{
    char *root = scratch("matrix");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.6.6f1\n");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"layerMatrix\": true }\n");
#define A_SPHERE(id, object) \
    "--- !u!135 &" #id "\nSphereCollider:\n  m_GameObject: {fileID: " #object "}\n  m_Enabled: 1\n  m_Radius: 0.5\n" \
    "  m_Center: {x: 0, y: 0, z: 0}\n"
    put(root, "Assets/Haunt.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n"
        "  - component: {fileID: 103}\n  - component: {fileID: 104}\n  m_Layer: 8\n  m_Name: Haunt\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:\n  - {fileID: 201}\n"
        "  m_Father: {fileID: 0}\n"
        "--- !u!114 &102\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 1\n"
        A_SPHERE(103, 100)
        A_SPHERE(104, 100)
        "--- !u!1 &200\nGameObject:\n  m_Component:\n  - component: {fileID: 201}\n  - component: {fileID: 203}\n"
        "  m_Layer: 0\n  m_Name: Floor\n  m_IsActive: 1\n"
        "--- !u!4 &201\nTransform:\n  m_GameObject: {fileID: 200}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 2, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n"
        "  m_Father: {fileID: 101}\n"
        A_SPHERE(203, 200));
#undef A_SPHERE
    put(root, "Assets/Haunt.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000001\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[4096];
    const layer_matrix matrix = matrix_without_0_and_8_and_31();
    char line[512];
    // What the bake makes of 6000.0's line, of 6000.6's, and of the one 6000.6.0 wrote
    static const struct { const char *before, *after; } forms[] = {{"", ""}, {"", "u"}, {"{_typeName: unsigned int, _data: ", "}"}};
    enum { FORMS = sizeof forms / sizeof forms[0] };
    unity_sources read[FORMS];
    for (int i = 0; i < FORMS; i++) {
        snprintf(line, sizeof line, "  m_LayerCollisionMatrix: %s%s%s\n", forms[i].before, matrix.digits, forms[i].after);
        physics_matrix_put(root, line);
        PURR_REQUIRE(bake_saying(assets, box3d, 1, &read[i], said, sizeof said));
        PURR_CHECK(says(said, ""));
        const char *haunt = text_of(&read[i], "Assets/Haunt.prefab");
        PURR_CHECK(has(haunt, "Box3D.CollisionFilter { category = 256, mask = 0x1FFFFFFFE };\n"));
        PURR_CHECK(has(haunt, "Box3D.CollisionFilter { category = 1, mask = 0x17FFFFEFF };\n"));
        const char *all = text_of(&read[i], UNITY_SOURCE_PATH);
        PURR_CHECK(has(all, "    const int[32] COLLIDES = [0x7FFFFEFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, "
                            "0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFE, 0xFFFFFFFF"));
        PURR_CHECK(has(all, "0xFFFFFFFF, 0xFFFFFFFE];\n"));
    }
    for (int form = 1; form < FORMS; form++) {
        PURR_REQUIRE(read[0].count == read[form].count);
        for (int i = 0; i < read[0].count; i++) {
            const char *same = text_of(&read[form], read[0].items[i].path);
            PURR_REQUIRE(same);
            PURR_CHECK(says(same, read[0].items[i].text));
        }
    }
    for (int form = 0; form < FORMS; form++) unity_sources_free(&read[form]);
    // `digits` of the matrix's and `after` them: another type's letter, one no editor writes, two of them, a row too few,
    // a row too many, half a row, a digit that is none, no row, a list in another form; then nothing after the key, and
    // no line
    static const struct { int digits; const char *after; bool unreadable; } others[] = {
        {MATRIX_DIGITS, "l", true}, {MATRIX_DIGITS, "z", true}, {MATRIX_DIGITS, "uu", true}, {MATRIX_DIGITS - MATRIX_ROW, "u", true},
        {MATRIX_DIGITS, "ffffffff", true}, {MATRIX_DIGITS - MATRIX_ROW / 2, "", true}, {MATRIX_DIGITS - 1, "x", true},
        {0, "u", true}, {0, "[1]", true}, {0, "", false}, {-1, "", false},
    };
    for (size_t i = 0; i < sizeof others / sizeof others[0]; i++) {
        snprintf(line, sizeof line, "  m_LayerCollisionMatrix: %.*s%s\n", others[i].digits, matrix.digits, others[i].after);
        physics_matrix_put(root, others[i].digits < 0 ? "" : line);
        PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
        char written[300];
        snprintf(written, sizeof written, "%.*s%s", others[i].digits < 0 ? 0 : others[i].digits, matrix.digits, others[i].after);
        PURR_CHECK(says(said, others[i].unreadable ? matrix_unread("DynamicsManager.asset", "Physics", written) : ""));
        const char *haunt = text_of(&s, "Assets/Haunt.prefab");
        PURR_CHECK(has(haunt, "Box3D.CollisionFilter { category = 256, mask = 0x1FFFFFFFF };\n"));
        PURR_CHECK(has(haunt, "Box3D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n"));
        unity_sources_free(&s);
    }
    char *file = path_join(root, "ProjectSettings/DynamicsManager.asset");
    sys_remove_tree(file);
    free(file);
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(says(said, ""));
    PURR_CHECK(has(text_of(&s, "Assets/Haunt.prefab"), "Box3D.CollisionFilter { category = 256, mask = 0x1FFFFFFFF };\n"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A physics settings file the bake can't read, or only as far as a merge's conflict markers, is said once, with what is
// wrong with it, and the layers then meet as Unity's default has them; so is Tags and Layers' where the code names a
// layer. (With no file at all nothing is said: the test above)
PURR_TEST(unity_own_physics_a_settings_file_that_cannot_be_read_is_said)
{
    char *root = scratch("unread");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.6.6f1\n");
    put(root, "Assets/Haunt.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 103}\n"
        "  m_Layer: 8\n  m_Name: Haunt\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n"
        "  m_Father: {fileID: 0}\n"
        "--- !u!135 &103\nSphereCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Radius: 0.5\n"
        "  m_Center: {x: 0, y: 0, z: 0}\n");
    put(root, "Assets/Haunt.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000001\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[4096], expected[4096];
    for (int i = 0; i < SETTINGS_UNREAD; i++) {
        // Physics' own, with nothing in the code that asks for it but the collider
        put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
            "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [], \"layerMatrix\": true }\n");
        put(root, "ProjectSettings/DynamicsManager.asset", settings_unread[i].text);
        PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
        PURR_CHECK(says(said, settings_unread_said(expected, sizeof expected, &settings_unread[i], "DynamicsManager.asset",
                                                   "settings, where every layer collides with every other")));
        PURR_CHECK(has(text_of(&s, "Assets/Haunt.prefab"), "Box3D.CollisionFilter { category = 256, mask = 0x1FFFFFFFF };\n"));
        unity_sources_free(&s);
        // Tags and Layers, which the code's `LayerMask.GetMask("Water", "Ghost")` asks for: Unity's own layer all the
        // same, and nothing said of the project's, which may be there
        physics_matrix_put(root, "");
        put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
            "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
            "  \"layers\": [{ \"layer\": \"Water\", \"name\": \"Water\" }, { \"layer\": \"Ghost\", \"name\": \"Ghost\" }] }\n");
        put(root, "ProjectSettings/TagManager.asset", settings_unread[i].text);
        PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
        PURR_CHECK(says(said, settings_unread_said(expected, sizeof expected, &settings_unread[i], "TagManager.asset",
                                                   "layers")));
        PURR_CHECK(has(text_of(&s, UNITY_SOURCE_PATH), "    const int Water = 4;\n"));
        unity_sources_free(&s);
        char *tags = path_join(root, "ProjectSettings/TagManager.asset");
        sys_remove_tree(tags);
        free(tags);
    }
    free(assets);
    free(root);
}

// The text from the first line of `from` in `text` to the end of the namespace it begins (the first "\n}\n" after it),
// malloc'd, or NULL where it hasn't that line
static char *block_of(const char *text, const char *from)
{
    const char *at = text ? strstr(text, from) : NULL;
    const char *end = at ? strstr(at, "\n}\n") : NULL;
    if (!end) return NULL;
    const size_t n = (size_t)(end + 3 - at);
    char *block = malloc(n + 1);
    if (!block) abort();
    memcpy(block, at, n);
    block[n] = '\0';
    return block;
}

// Whether the bake's block of declarations in `all` that starts with the line `from` is the lowering's in a folder's
// expected Purr, `folder`'s (compiler/csharp/tests/<folder>): the two write the same text, which each says to change
// with the other
static bool block_as_lowered(const char *all, const char *folder, const char *from)
{
    char file[512];
    snprintf(file, sizeof file, PURR_BOX3D_PACKAGE "/../../compiler/csharp/tests/%s/%s.purr.expected", folder, folder);
    char *expected = sys_read_file(file, NULL);
    if (expected) {
        size_t n = 0;
        for (const char *c = expected; *c; c++) {
            if (*c != '\r') expected[n++] = *c;
        }
        expected[n] = '\0';
    }
    char *lowered = block_of(expected, from), *baked = block_of(all, from);
    const bool same = lowered && baked && strcmp(lowered, baked) == 0;
    if (!same) printf("    the bake's block is:\n%s\n    not %s's:\n%s\n", baked ? baked : "(none)", folder, lowered ? lowered : "(none)");
    free(lowered);
    free(baked);
    free(expected);
    return same;
}

// ...the bake's UnityEngine.LayerColliders
static bool colliders_as_lowered(const char *all, const char *folder)
{
    return block_as_lowered(all, folder, "// An object's colliders on the layer code set (UnitySetLayer)");
}

// `gameObject.layer` set from the game's simulated C# (the facts' "layersSet", with "objectLayers" and "layerMatrix",
// which the lowering gives it): the build declares UnityEngine.LayerColliders, which the lowering's UnitySetLayer calls,
// by the physics packages in it, the same text as the lowering's for a folder's C# of those packages, with each one's
// matrix (Physics 2D's too, which the code doesn't read). An object's second collider of a kind is a part of its own,
// which LayerColliders can't reach: a system keeps each such part on its object's layer, written only where there are
// such parts, of the package they're of. And the stages a system that sets a layer is before, which the lowering names
// in place of a package (LayerOrder): each the package's own where the build has the package, and one with nothing in
// it where it hasn't. Without "layersSet", none of it
PURR_TEST(unity_own_physics_layers_set_in_code)
{
    char *root = scratch("layers_set");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.85f2\n");
    static const char facts[] =
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"objectLayers\": true,\n  \"layerMatrix\": true,\n  \"layersSet\": true }\n";
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    // Shade: two boxes on layer 8, the second a part of its own
#define A_SHADE(more)                                                                                                    \
    "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"                                                                        \
    "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n" more     \
    "  m_Layer: 8\n  m_Name: Shade\n  m_IsActive: 1\n"                                                                   \
    "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"           \
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n"                     \
    "  m_Father: {fileID: 0}\n"                                                                                          \
    "--- !u!65 &102\nBoxCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Size: {x: 1, y: 1, z: 1}\n"       \
    "  m_Center: {x: 0, y: 0, z: 0}\n"
#define SECOND_BOX                                                                                                       \
    "--- !u!65 &103\nBoxCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Size: {x: 1, y: 1, z: 1}\n"       \
    "  m_Center: {x: 2, y: 0, z: 0}\n"
    put(root, "Assets/Shade.prefab", A_SHADE("  - component: {fileID: 103}\n") SECOND_BOX);
    put(root, "Assets/Shade.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000001\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[4096];
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "error"));
    const char *all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(colliders_as_lowered(all, "identity-layers-set"));
    PURR_CHECK(has(all, "    [Before(Box3D.PhysicsStages.Step)]\n    system PartLayers3D(mut World world, query (Box3D.CollisionFilter "
                        "filter, with Box3D.Part, without UnityEngine.Source) parts)\n"));
    PURR_CHECK(lacks(all, "Box2D") && lacks(all, "LayerMatrix2D"));
    PURR_CHECK(has(all, "namespace UnityEngine\n{\n    using PhysicsStep3D = Box3D.PhysicsStages;\n    enum PhysicsStep2D\n    {\n"
                        "        Step\n    }\n}\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Shade.prefab"), "        Box3D.Part;\n"));
    unity_sources_free(&s);
    // With Box2D in the build too: its block, and its matrix; no 2D part, so no system of 2D's
    PURR_REQUIRE(bake_saying(assets, both, 2, &s, said, sizeof said));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(has(all, "        else if (world.Has<Box2D.Body>(entity) || world.Has<Box2D.Part>(entity))\n"));
    PURR_CHECK(has(all, "namespace UnityEngine.LayerMatrix2D\n"));
    PURR_CHECK(has(all, "system PartLayers3D(") && lacks(all, "system PartLayers2D("));
    PURR_CHECK(has(all, "    using PhysicsStep3D = Box3D.PhysicsStages;\n    using PhysicsStep2D = Box2D.PhysicsStages;\n"));
    unity_sources_free(&s);
    // ...and with a second 2D box on an object of its own, 2D's system too
    put(root, "Assets/Flat.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n"
        "  - component: {fileID: 103}\n  m_Layer: 0\n  m_Name: Flat\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
        "--- !u!61 &102\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Density: 1\n"
        "  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n  m_EdgeRadius: 0\n"
        "--- !u!61 &103\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Density: 1\n"
        "  m_Offset: {x: 2, y: 0}\n  m_Size: {x: 1, y: 1}\n  m_EdgeRadius: 0\n");
    put(root, "Assets/Flat.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000002\n");
    PURR_REQUIRE(bake_saying(assets, both, 2, &s, said, sizeof said));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(has(all, "    [Before(Box2D.PhysicsStages.Step)]\n    system PartLayers2D(mut World world, query (with Box2D.Part, without "
                        "UnityEngine.Source) parts)\n"));
    PURR_CHECK(has(all, "                each.entity.Add(Box2D.CollisionFilter { category = 1L << layer, mask = mask });\n"));
    unity_sources_free(&s);
    // The 2D game alone, as a folder's lowers it (compiler/csharp/tests/identity-layers-set2d)
    static const unity_package box2d[] = {{PURR_BOX2D_PACKAGE, "Box2D"}};
    char *shade = path_join(root, "Assets/Shade.prefab");
    sys_remove_tree(shade);
    free(shade);
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(colliders_as_lowered(all, "identity-layers-set2d"));
    PURR_CHECK(lacks(all, "Box3D") && lacks(all, "system PartLayers3D("));
    PURR_CHECK(has(all, "    enum PhysicsStep3D\n    {\n        Step\n    }\n    using PhysicsStep2D = Box2D.PhysicsStages;\n"));
    unity_sources_free(&s);
    // A game with no collider and no physics package: the layer is the object's, with nothing to be before, and no
    // package is named
    char *flat = path_join(root, "Assets/Flat.prefab");
    sys_remove_tree(flat);
    free(flat);
    PURR_REQUIRE(bake_saying(assets, NULL, 0, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "error"));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(has(all, "    enum PhysicsStep3D\n    {\n        Step\n    }\n    enum PhysicsStep2D\n    {\n        Step\n    }\n"));
    PURR_CHECK(has(all, "    void LayerColliders(mut World world, Entity entity, int layer)\n    {\n    }\n"));
    PURR_CHECK(lacks(all, "Box3D") && lacks(all, "Box2D"));
    unity_sources_free(&s);
    // A Shade with one box: no part, so no system
    put(root, "Assets/Shade.prefab", A_SHADE(""));
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(has(all, "    void LayerColliders(mut World world, Entity entity, int layer)\n"));
    PURR_CHECK(lacks(all, "PartLayers"));
    unity_sources_free(&s);
    // ...and code that doesn't set a layer: no LayerColliders
    char *path = path_join(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX);
    sys_remove_tree(path);
    free(path);
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"objectLayers\": true }\n");
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(has(all, "component Layer"));
    PURR_CHECK(lacks(all, "LayerColliders") && lacks(all, "LayerMatrix") && lacks(all, "PhysicsStep"));
    unity_sources_free(&s);
#undef SECOND_BOX
#undef A_SHADE
    free(assets);
    free(root);
}

// A query's hit collider's object asked for in the game's simulated C# (`hit.collider.GetComponent<T>()`: the facts'
// "namesSource", which the lowering's UnityColliderObject gives it) in a project no asset of which holds a simulated
// object, as a project's first build is before its prefabs are made: the build declares UnityEngine.Source all the
// same, which that code asks an entity for (no entity then has it). Without the fact too, in a Unity project, whose
// types are the same whatever its scenes hold; a folder that is none declares it for the fact alone
PURR_TEST(unity_own_physics_source_named)
{
    char *root = scratch("source_named");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.85f2\n");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"namesSource\": true }\n");
    put(root, "Assets/Game.purr", "scene Main { }\n");
    char *assets = path_join(root, "Assets");
    static const unity_package box3d[] = {{PURR_BOX3D_PACKAGE, "Box3D"}};
    unity_sources s;
    static char said[4096];
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "error"));
    const char *all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(all && has(all, "namespace UnityEngine\n{\n    component Source\n    {\n"));
    unity_sources_free(&s);
    // ...and without the fact
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [] }\n");
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(all && has(all, "component Source") && has(all, "mut SceneLoads.Scenes scenes"));
    // A type of UnityEngine's own hides a class of its name from every scene's text: there is none but those the bake
    // refuses such a class for, by a message that says to rename it (written_name)
    for (const char *line = all ? strstr(all, "namespace UnityEngine\n{\n") : NULL; line && *line != '}'; line = strchr(line, '\n') + 1) {
        static const char *const kinds[] = {"    component ", "    [Sparse] component ", "    [SceneContainer] component ", "    singleton ", "    struct ", "    enum ", "    using "};
        static const char *const refused[] = {"Source\n", "SceneContainer {", "Layer "};
        for (size_t k = 0; k < sizeof kinds / sizeof kinds[0]; k++) {
            if (strncmp(line, kinds[k], strlen(kinds[k])) != 0) continue;
            bool is = false;
            for (size_t i = 0; i < sizeof refused / sizeof refused[0]; i++) is |= strncmp(line + strlen(kinds[k]), refused[i], strlen(refused[i])) == 0;
            PURR_CHECK(is);
        }
    }
    unity_sources_free(&s);
    char *version = path_join(root, "ProjectSettings/ProjectVersion.txt");
    sys_remove(version);
    free(version);
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(!all || lacks(all, "component Source"));
    unity_sources_free(&s);
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"namesSource\": true }\n");
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(all && has(all, "component Source"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// `[After(Stages.Physics)]` or `[Before(Stages.Physics)]` in the game's simulated C# (the facts' "physicsSteps", which
// the lowering's TickOrder gives it), in code that sets no layer: the build declares the two steps the lowering names,
// each the package's own where the build has it and one with nothing in it where it hasn't, and nothing of layers
PURR_TEST(unity_own_physics_steps_named)
{
    char *root = scratch("steps_named");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.85f2\n");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"physicsSteps\": true }\n");
    put(root, "Assets/Game.purr", "scene Main { }\n");
    char *assets = path_join(root, "Assets");
    static const unity_package box3d[] = {{PURR_BOX3D_PACKAGE, "Box3D"}};
    unity_sources s;
    static char said[4096];
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "error"));
    const char *all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(all && has(all, "    using PhysicsStep3D = Box3D.PhysicsStages;\n    enum PhysicsStep2D\n    {\n        Step\n    }\n"));
    PURR_CHECK(all && lacks(all, "LayerColliders") && lacks(all, "LayerMatrix") && lacks(all, "component Layer"));
    unity_sources_free(&s);
    PURR_REQUIRE(bake_saying(assets, NULL, 0, &s, said, sizeof said));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(all && has(all, "    enum PhysicsStep3D\n    {\n        Step\n    }\n    enum PhysicsStep2D\n    {\n        Step\n    }\n"));
    PURR_CHECK(all && lacks(all, "Box3D") && lacks(all, "Box2D"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// Physics2D.IgnoreCollision or GetIgnoreCollision in the game's simulated C# (the facts' "ignoresCollisions2D", which
// the lowering gives it): the build declares Physics2D's statics that the match keeps, UnityEngine.Physics2DStatics,
// which the lowering hands a method that ignores a pair or asks of one, and the system that tells Box2D of the pairs,
// the same text as the lowering's for a folder's C# (compiler/csharp/tests/identity-ignore2d). Its file is given purr
// before the game's lowered C#, so the system, inside Box2D's stage, is written above the game's: one below them would
// order a system of the game's that asks the physics before itself, between Box2D's Enter and the step, where Leave
// writes over the speeds it sets (purrc_e2e_identity_ignore2d_run). Without the fact, none of it, and no system of it
// in the game's tick
PURR_TEST(unity_own_physics_ignored_pairs_in_code)
{
    char *root = scratch("ignored_pairs");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.85f2\n");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"ignoresCollisions2D\": true }\n");
    put(root, UNITY_CSHARP_FOLDER "Game.purr", "system Jump(mut Box2D.Body body, Box2D.Physics physics) { }\n");
    put(root, "Assets/Flat.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n"
        "  m_Layer: 0\n  m_Name: Flat\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
        "--- !u!61 &102\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Density: 1\n"
        "  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n  m_EdgeRadius: 0\n");
    put(root, "Assets/Flat.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000003\n");
    char *assets = path_join(root, "Assets");
    static const unity_package box2d[] = {{PURR_BOX2D_PACKAGE, "Box2D"}};
    unity_sources s;
    static char said[4096];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "error"));
    const char *all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(block_as_lowered(all, "identity-ignore2d", "// Physics2D's statics that the match keeps, as a simulated class's are"));
    PURR_CHECK(given_before(&s, UNITY_SOURCE_PATH, UNITY_CSHARP_FOLDER "Game.purr"));
    unity_sources_free(&s);
    // ...and code that doesn't: none
    char *path = path_join(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX);
    sys_remove_tree(path);
    free(path);
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [] }\n");
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(lacks(all, "Physics2DStatics") && lacks(all, "IgnoredPairs2D") && lacks(all, "IgnorePairs"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A Rigidbody2D's mass or inertia set in the game's simulated C#, another object's too (the facts' "weighsEveryBody2D"):
// the build declares no system for the Weights, which the Box2D package's own Weigh gives Box2D. One of the game's
// inside the physics stage would order the game's systems written above it that write a Body between Enter and the
// step, where what they write is lost (packages/box2d/test/weight_speeds_test.c)
PURR_TEST(unity_own_physics_weights_in_code)
{
    char *root = scratch("weights");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.85f2\n");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"weighsEveryBody2D\": true }\n");
    put(root, "Assets/Flat.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n"
        "  m_Layer: 0\n  m_Name: Flat\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
        "--- !u!61 &102\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Density: 1\n"
        "  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n  m_EdgeRadius: 0\n");
    put(root, "Assets/Flat.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000003\n");
    char *assets = path_join(root, "Assets");
    static const unity_package box2d[] = {{PURR_BOX2D_PACKAGE, "Box2D"}};
    unity_sources s;
    static char said[4096];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "error"));
    const char *all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(lacks(all, "Weigh2D") && lacks(all, "Box2D.Weigh(") && lacks(all, "Stage(Box2D.PhysicsStages.Step"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// Physics 2D's Layer Collision Matrix changed from the game's simulated C# (the facts' "layerMatrix2DSet", with
// "layersSet" and "objectLayers" where it sets an object's layer too): the build declares Physics2DStatics' rows and the
// system that hands them to Box2D, and UnityEngine.LayerColliders, the same text as the lowering's for a folder's C#
// (identity-layers-live2d), and the project's matrix they start from. Every 2D collider is baked meeting every layer and
// `layered`, Default's too, which a game whose code doesn't change the matrix bakes with no filter at all. One
// assembly's code that reads the matrix as the project's while another's changes it is an error that says where to
// read it
PURR_TEST(unity_own_physics_layer_matrix_in_code)
{
    char *root = scratch("layer_matrix");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.85f2\n");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"objectLayers\": true,\n  \"layersSet\": true,\n  \"layerMatrix2DSet\": true }\n");
    put(root, UNITY_CSHARP_FOLDER "Game.purr", "system Jump(mut Box2D.Body body, Box2D.Physics physics) { }\n");
    put(root, "Assets/Flat.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n"
        "  m_Layer: 0\n  m_Name: Flat\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
        "--- !u!61 &102\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Density: 1\n"
        "  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n  m_EdgeRadius: 0\n");
    put(root, "Assets/Flat.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000003\n");
    char *assets = path_join(root, "Assets");
    static const unity_package box2d[] = {{PURR_BOX2D_PACKAGE, "Box2D"}};
    unity_sources s;
    static char said[4096];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "error"));
    const char *all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(block_as_lowered(all, "identity-layers-live2d", "// Physics2D's statics that the match keeps, as a simulated class's are"));
    PURR_CHECK(given_before(&s, UNITY_SOURCE_PATH, UNITY_CSHARP_FOLDER "Game.purr")); // (as the pairs' are)
    PURR_CHECK(colliders_as_lowered(all, "identity-layers-live2d"));
    PURR_CHECK(has(all, "namespace UnityEngine.LayerMatrix2D\n{\n    const int[32] COLLIDES = [0xFFFFFFFF, "));
    PURR_CHECK(has(text_of(&s, "Assets/Flat.prefab"), "Box2D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF, layered = true };"));
    unity_sources_free(&s);
    // ...with pairs ignored too: both, in one singleton
    char *path = path_join(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX);
    sys_remove_tree(path);
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"ignoresCollisions2D\": true,\n  \"layerMatrix2DSet\": true }\n");
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(has(all, "        List<Box2D.IgnoredPair> applied;\n        List<int> layerRows;\n        List<int> layerRowsApplied;\n    }\n"));
    PURR_CHECK(has(all, "system IgnoredPairs2D(") && has(all, "system LayerRows2D("));
    unity_sources_free(&s);
    // ...and code that doesn't: none of it, and the collider on Default with no filter
    sys_remove_tree(path);
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [] }\n");
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(lacks(all, "Physics2DStatics") && lacks(all, "LayerRows2D") && lacks(all, "UseLayerMatrix"));
    PURR_CHECK(lacks(text_of(&s, "Assets/Flat.prefab"), "Box2D.CollisionFilter"));
    unity_sources_free(&s);
    // ...and one assembly's code reading the matrix as the project's while another's changes it
    sys_remove_tree(path);
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"layerMatrix2D\": true }\n");
    put(root, UNITY_CSHARP_FOLDER "Rules" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Rules\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"layerMatrix2DSet\": true }\n");
    PURR_CHECK(!bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(has(said, "error: simulated code in assembly Game reads Physics 2D's Layer Collision Matrix, but "
                         "doesn't see the changes assembly Rules makes to it at runtime. Read it through a method in "
                         "Rules that Game calls\n"));
    unity_sources_free(&s);
    free(path);
    free(assets);
    free(root);
}

// A simulated class whose code turns its object's collider off and on (`GetComponent<Collider>().enabled`: its facts
// say `switchesColliders`, Lowerer.Unity.Physics.Switch.cs): the collider's entity's filter is the switch, and the first
// collider of an object of the class is its own entity's, and each other a part with a filter of its own. A collider off
// in the Inspector is baked there, off (no category, no mask), since the code may turn it on. Off in the Inspector on an
// object of no such class, it isn't the simulation's
PURR_TEST(unity_own_physics_a_class_that_turns_its_collider_off)
{
    char *root = scratch("switches");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Switcher\", \"class\": \"Game.Switcher\", "
        "\"file\": \"Assets/Scripts/Switcher.cs\", \"line\": 4, \"fields\": [], \"requires\": [], \"switchesColliders\": true, "
        "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": [], \"objectLayers\": true, \"layerMatrix\": true}\n");
    put(root, "Assets/Scripts/Switcher.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
#define A_BOX(id, enabled, x)                                                                                            \
    "--- !u!65 &" id "\nBoxCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: " enabled                             \
    "\n  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: " x ", y: 0, z: 0}\n"
#define A_SPHERE(id, enabled)                                                                                            \
    "--- !u!135 &" id "\nSphereCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: " enabled                          \
    "\n  m_Radius: 0.5\n  m_Center: {x: 0, y: 0, z: 0}\n"
    static const char one[] = "  - component: {fileID: 103}\n";
    static const char two[] = "  - component: {fileID: 103}\n  - component: {fileID: 104}\n";
    // A door that starts open: its one box off in the Inspector
    kicker_prefab(root, "Door", "7e570000000000000000000000000001", one, A_BOX("103", "0", "0"));
    // Three boxes, the first and the third off: the object's own, off, the second a part, on, and the third a part, off
    kicker_prefab(root, "Pair", "7e570000000000000000000000000002",
                  "  - component: {fileID: 103}\n  - component: {fileID: 104}\n  - component: {fileID: 105}\n",
                  A_BOX("103", "0", "0") A_BOX("104", "1", "2") A_BOX("105", "0", "4"));
    // A box and a sphere, both on; and a box on with a sphere off, which code may turn on
    kicker_prefab(root, "Lid", "7e570000000000000000000000000003", two, A_BOX("103", "1", "0") A_SPHERE("104", "1"));
    kicker_prefab(root, "Trap", "7e570000000000000000000000000004", two, A_BOX("103", "1", "0") A_SPHERE("104", "0"));
    // On a Rigidbody, a trigger and one that is off weigh nothing, and have what they'd weigh on and solid: what Box3D leaves
    // out until then
    kicker_prefab(root, "Crate", "7e570000000000000000000000000006",
                  "  - component: {fileID: 106}\n  - component: {fileID: 103}\n  - component: {fileID: 104}\n  - component: {fileID: 105}\n",
                  "--- !u!114 &106\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 2\n" A_BOX("103", "1", "0")
                  A_SPHERE("104", "0") "--- !u!135 &105\nSphereCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                  "  m_IsTrigger: 1\n  m_Radius: 0.5\n  m_Center: {x: 0, y: 0, z: 0}\n");
    // No class: a box off in the Inspector isn't the simulation's
    put(root, "Assets/Plain.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 103}\n"
        "  m_Name: Plain\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
        A_BOX("103", "0", "0"));
    put(root, "Assets/Plain.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000005\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_CHECK(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(says(said, ""));
    PURR_CHECK(has(text_of(&s, "Assets/Lid.prefab"), "    Box3D.Box;\n    Box3D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Lid.prefab"), "        Box3D.Part;\n        Box3D.Sphere;\n"
                                                    "        Box3D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Trap.prefab"), "        Box3D.Part;\n        Box3D.Sphere;\n"
                                                     "        Box3D.CollisionFilter { category = 0, mask = 0x0 };\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Door.prefab"), "    Box3D.Box;\n    Box3D.CollisionFilter { category = 0, mask = 0x0 };\n"));
    const char *crate = text_of(&s, "Assets/Crate.prefab");
    PURR_CHECK(has(crate, "        Box3D.Sphere;\n        Box3D.CollisionFilter { category = 0, mask = 0x0 };\n"));
    PURR_CHECK(has(crate, "        Box3D.Sphere { sensor = true };\n") && lacks(crate, "density"));
    const char *pair = text_of(&s, "Assets/Pair.prefab");
    PURR_CHECK(has(pair, "    Box3D.Box;\n    Box3D.CollisionFilter { category = 0, mask = 0x0 };\n"));
    PURR_CHECK(has(pair, "        Box3D.Part;\n        Box3D.Box { offset = float3(2, 0, 0) };\n"
                         "        Box3D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n"));
    PURR_CHECK(has(pair, "        Box3D.Part;\n        Box3D.Box { offset = float3(4, 0, 0) };\n"
                         "        Box3D.CollisionFilter { category = 0, mask = 0x0 };\n"));
    PURR_CHECK(lacks(text_of(&s, "Assets/Plain.prefab"), "Box3D"));
    unity_sources_free(&s);
#undef A_BOX
#undef A_SPHERE
    free(assets);
    free(root);
}

// A field set to a collider of another object (`public Collider wall;`) names that collider: the object's entity for its
// first, the part it is for another, whether the object is beside this one, this one itself, or in an instance of a
// prefab; and none for one the match doesn't have. In a game whose code switches another object's collider (the facts'
// "switchesEveryCollider"), every object's colliders have filters of their own, a part is marked with which of its
// object's it is ("namesColliderParts"), and one that is off is baked off; in one whose code doesn't, none of it
PURR_TEST(unity_own_physics_a_field_set_to_a_collider)
{
    char *root = scratch("named");
#define A_KEEPER(more)                                                                                                   \
    "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Keeper\", \"class\": \"Game.Keeper\", "              \
    "\"file\": \"Assets/Scripts/Keeper.cs\", \"line\": 4, \"fields\": ["                                                 \
    "{\"name\": \"first\", \"key\": \"first\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0}, "                     \
    "{\"name\": \"second\", \"key\": \"second\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0}, "                   \
    "{\"name\": \"placed\", \"key\": \"placed\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0}, "                   \
    "{\"name\": \"mine\", \"key\": \"mine\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0}], \"requires\": [], "    \
    "\"methods\": [], \"commands\": []}], \"shapes\": [{\"form\": \"entity\", \"type\": \"Entity\", \"of\": \"Collider\"}], " \
    "\"enums\": []" more "}\n"
#define A_BOX(id, object, enabled, x)                                                                                    \
    "--- !u!65 &" id "\nBoxCollider:\n  m_GameObject: {fileID: " object "}\n  m_Enabled: " enabled                       \
    "\n  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: " x ", y: 0, z: 0}\n"
#define A_BALL(id, object, enabled)                                                                                      \
    "--- !u!135 &" id "\nSphereCollider:\n  m_GameObject: {fileID: " object "}\n  m_Enabled: " enabled                   \
    "\n  m_Radius: 0.5\n  m_Center: {x: 0, y: 0, z: 0}\n"
#define PLACED(id, object) \
    "--- !u!4 &" id "\nTransform:\n  m_GameObject: {fileID: " object "}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
    static const char door[] = "7e570000000000000000000000000001";
    put(root, "Assets/Scripts/Keeper.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    put(root, "Assets/Door.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 103}\n"
        "  - component: {fileID: 104}\n  m_Name: Door\n  m_IsActive: 1\n" PLACED("101", "100")
        A_BOX("103", "100", "1", "0") A_BALL("104", "100", "0"));
    put(root, "Assets/Door.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000001\n");
    char scene[8192];
    snprintf(scene, sizeof scene,
        "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &200\nGameObject:\n  m_Component:\n  - component: {fileID: 201}\n  - component: {fileID: 202}\n"
        "  - component: {fileID: 203}\n  - component: {fileID: 204}\n  m_Name: Keeper\n  m_IsActive: 1\n" PLACED("201", "200")
        "--- !u!114 &202\nMonoBehaviour:\n  m_GameObject: {fileID: 200}\n  m_Enabled: 1\n"
        "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000cafe, type: 3}\n"
        "  first: {fileID: 303}\n  second: {fileID: 304}\n  placed: {fileID: 504}\n  mine: {fileID: 204}\n"
        A_BOX("203", "200", "1", "0") A_BOX("204", "200", "1", "3")
        "--- !u!1 &300\nGameObject:\n  m_Component:\n  - component: {fileID: 301}\n  - component: {fileID: 303}\n"
        "  - component: {fileID: 304}\n  m_Name: Wall\n  m_IsActive: 1\n" PLACED("301", "300")
        A_BOX("303", "300", "1", "0") A_BALL("304", "300", "0")
        "--- !u!135 &504 stripped\nSphereCollider:\n  m_CorrespondingSourceObject: {fileID: 104, guid: %s, type: 3}\n"
        "  m_PrefabInstance: {fileID: 500}\n  m_PrefabAsset: {fileID: 0}\n"
        "--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications: []\n"
        "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: %s, type: 3}\n"
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 201}\n  - {fileID: 301}\n  - {fileID: 500}\n",
        door, door);
    put(root, "Assets/Hall.unity", scene);
    put(root, "Assets/Hall.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00d\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, A_KEEPER(", \"switchesEveryCollider\": true, \"namesColliderParts\": true"));
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(says(said, ""));
    const char *hall = text_of(&s, "Assets/Hall.unity");
    PURR_CHECK(has(hall, "Keeper { first = Wall, second = Wall.SphereCollider_1, placed = Door.SphereCollider_1, mine = Keeper.BoxCollider_2 };\n"));
    PURR_CHECK(has(hall, "        Box3D.Part;\n"));
    PURR_CHECK(has(hall, "UnityColliderPart { collider = 1 };\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Door.prefab"), "        Box3D.Sphere;\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Door.prefab"), "        Box3D.CollisionFilter { category = 0, mask = 0x0 };\n"));
    unity_sources_free(&s);
    // ...and where no code switches one: the balls, off, aren't the match's, and a field set to one names none
    char *path = path_join(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX);
    sys_remove_tree(path);
    free(path);
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, A_KEEPER(""));
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    hall = text_of(&s, "Assets/Hall.unity");
    PURR_CHECK(lacks(hall, "Sphere") && lacks(hall, "UnityColliderPart"));
    PURR_CHECK(has(hall, "Keeper { first = Wall, second = default, placed = default, mine = Keeper.BoxCollider_2 };\n"));
    unity_sources_free(&s);
#undef A_KEEPER
#undef A_BOX
#undef A_BALL
#undef PLACED
    free(assets);
    free(root);
}

// A build with no Box3D: what Unity's physics components are on says so, at each object, and the bake fails; a project
// with no physics component needs none
PURR_TEST(unity_own_physics_without_box3d)
{
    unity_sources s;
    static char said[16384];
    PURR_CHECK(!bake_saying(PROJECT "/Assets", NULL, 0, &s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Fixture/Yard.unity: error: Floor (\"Floor\") has a BoxCollider, but the build has no "
                         "Box3D package. Build with purr unity, which adds it, or run `purr add box3d`\n"));
    PURR_CHECK(has(said, "Assets/Fixture/Yard.unity: error: Ball (\"Ball\") has a PurrRigidbody, "));
    PURR_CHECK(has(said, "Assets/Fixture/Crate.prefab: error: Crate (\"\") has a PurrRigidbody, "));
    PURR_CHECK(lacks(said, "Heavy")); // Crate.prefab's, said there
    unity_sources_free(&s);
}

// Whether `said` is `expected`, saying how it isn't.
static bool says(const char *said, const char *expected)
{
    if (strcmp(said, expected) == 0) return true;
    printf("    said:\n%s\n    not:\n%s\n", said, expected);
    return false;
}

// The bake of a project of its own, and the text it writes of the project's settings, or NULL
static char *settings_of(const char *root, const unity_package *packages, const int count, char *said, const size_t capacity)
{
    char *assets = path_join(root, "Assets");
    unity_sources s;
    char *text = NULL;
    if (bake_saying(assets, packages, count, &s, said, capacity)) {
        const char *settings = text_of(&s, UNITY_PROJECT_PATH);
        if (settings) {
            const size_t n = strlen(settings) + 1;
            text = malloc(n);
            if (text) memcpy(text, settings, n);
        }
        unity_sources_free(&s);
    }
    free(assets);
    return text;
}

// The project's settings of the match, gravity as Box3D's: what they give, and that Fixed Timestep gives nothing, as the
// match's rate is given as the game starts.
PURR_TEST(unity_own_physics_project_settings)
{
    static char said[4096];
    char *root = scratch("settings");
    // No ProjectSettings of the editor's: no Unity project, and nothing of its settings
    put(root, "Assets/Game.purr", "scene Main { }\n");
    char *text = settings_of(root, box3d, 1, said, sizeof said);
    PURR_CHECK(text == NULL);
    // Unity's defaults where a file says nothing: gravity -9.81 with a bounce threshold of 2
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.85f2\n");
    text = settings_of(root, box3d, 1, said, sizeof said);
    PURR_CHECK(has(text, "        physics.gravity = float3(0, -9.81, 0);\n        physics.bounceSpeed = 2;\n        Box3D.SetSpinLimit(physics, 50);\n"));
    PURR_CHECK(says(said, ""));
    free(text);
    // Default Max Angular Speed as it's written, with no sign, and a number where it's none
    static const char *const spins[][2] = {{"7", "7"}, {"0", "0"}, {"-3", "3"}, {"Infinity", "1e+09"}, {"nan", "1e+09"}};
    for (size_t i = 0; i < sizeof spins / sizeof spins[0]; i++) {
        char file[256], line[96];
        snprintf(file, sizeof file, "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n--- !u!55 &1\nPhysicsManager:\n  m_ObjectHideFlags: 0\n"
                                    "  m_DefaultMaxAngularSpeed: %s\n", spins[i][0]);
        snprintf(line, sizeof line, "        Box3D.SetSpinLimit(physics, %s);\n", spins[i][1]);
        put(root, "ProjectSettings/DynamicsManager.asset", file);
        text = settings_of(root, box3d, 1, said, sizeof said);
        PURR_CHECK(has(text, line) && says(said, ""));
        free(text);
    }
    // With no Box3D in the build, no gravity of its
    text = settings_of(root, NULL, 0, said, sizeof said);
    PURR_CHECK(lacks(text, "Box3D"));
    free(text);
    // Fixed Timestep is Unity's own physics': no rate of the match's, and nothing said of one that's no whole rate
    put(root, "ProjectSettings/TimeManager.asset", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!5 &1\nTimeManager:\n"
                                                   "  m_ObjectHideFlags: 0\n  Fixed Timestep: 0.03\n");
    text = settings_of(root, box3d, 1, said, sizeof said);
    PURR_CHECK(lacks(text, "tickRate") && says(said, ""));
    free(text);
    // Queries Hit Triggers off: the simulation's queries meet triggers unless one says Ignore, as Unity's do with it
    // on, so it is said where the simulated code asks one (its lowered C# has Unity's queries), and nowhere else
    put(root, "ProjectSettings/DynamicsManager.asset", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!55 &1\n"
                                                       "PhysicsManager:\n  m_ObjectHideFlags: 0\n  m_QueriesHitTriggers: 0\n");
    text = settings_of(root, box3d, 1, said, sizeof said);
    PURR_CHECK(says(said, ""));
    free(text);
    static const char asks[] = "settings\n{\n    tickRate = 30;\n}\n"
                               "Box3D.QueryFilter UnityQueryFilter(int layers)\n{\n"
                               "    return Box3D.QueryFilter { category = -1, mask = long(layers) };\n}\n";
    put(root, UNITY_CSHARP_FOLDER "Game.purr", asks);
    text = settings_of(root, box3d, 1, said, sizeof said);
    PURR_CHECK(says(said, "ProjectSettings/DynamicsManager.asset: warning: Queries Hit Triggers is off, but simulated "
                          "queries still hit triggers. Pass QueryTriggerInteraction.Ignore to each query that "
                          "shouldn't, or turn the setting on (Project Settings > Physics)\n"));
    free(text);
    put(root, "ProjectSettings/DynamicsManager.asset", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!55 &1\n"
                                                       "PhysicsManager:\n  m_ObjectHideFlags: 0\n  m_QueriesHitTriggers: 1\n");
    text = settings_of(root, box3d, 1, said, sizeof said);
    PURR_CHECK(says(said, ""));
    free(text);
    // What the match does its own way is said where it's changed, all of it at once: not at Unity's default, and what
    // matters to code alone only where there's such code
#define PHYSICS(fields) "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!55 &1\nPhysicsManager:\n  m_ObjectHideFlags: 0\n" fields
    static const char *const changed[][2] = {
        {PHYSICS("  m_SleepThreshold: 0.005\n  m_DefaultSolverIterations: 6\n  m_DefaultSolverVelocityIterations: 1\n"
                 "  m_FastMotionThreshold: 3.4028235e+38\n  m_GenerateOnTriggerStayEvents: 0\n  m_DefaultContactOffset: 0.001\n"), ""},
        {PHYSICS("  m_FrictionType: 1\n"), "ProjectSettings/DynamicsManager.asset: warning: Project Settings > Physics has "
                                           "Friction Type changed, which does nothing in the match. Reset it\n"},
        {PHYSICS("  m_DefaultSolverIterations: 12\n  m_SolverType: 1\n  m_QueriesHitBackfaces: 1\n"),
         "ProjectSettings/DynamicsManager.asset: warning: Project Settings > Physics has Default Solver Iterations, "
         "Queries Hit Backfaces and Solver Type changed, which do nothing in the match. Reset them\n"},
    };
#undef PHYSICS
    for (size_t i = 0; i < sizeof changed / sizeof changed[0]; i++) {
        put(root, "ProjectSettings/DynamicsManager.asset", changed[i][0]);
        text = settings_of(root, box3d, 1, said, sizeof said);
        PURR_CHECK(says(said, changed[i][1]));
        free(text);
    }
    free(root);
}

// A Physics Material's Static Friction does nothing in the match: said once of a material whose two differ, however many have it
PURR_TEST(unity_own_physics_static_friction)
{
    char *root = scratch("still"), *assets = path_join(root, "Assets");
    static const char *const stills[][2] = {
        {"0.1", ""}, {"0.6", "Assets/Ice.physicMaterial: warning: Ice has a Static Friction of its own, which does nothing in the match. "
                             "Set it to its Dynamic Friction, 0.1\n"}};
    for (size_t i = 0; i < sizeof stills / sizeof stills[0]; i++) {
        char text[512];
        static char said[4096];
        snprintf(text, sizeof text, "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n--- !u!134 &13400000\nPhysicsMaterial:\n  m_Name: Ice\n"
                                    "  m_DynamicFriction: 0.1\n  m_StaticFriction: %s\n", stills[i][0]);
        put(root, "Assets/Ice.physicMaterial", text);
        put(root, "Assets/Ice.physicMaterial.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000009\n");
        for (int k = 0; k < 3; k++) {
            char name[16], guid[40];
            snprintf(name, sizeof name, "Crate%d", k);
            snprintf(guid, sizeof guid, "7e57000000000000000000000000000%d", k);
            unitys_prefab(root, name, guid, "  - component: {fileID: 103}\n",
                          "--- !u!65 &103\nBoxCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Size: {x: 1, y: 1, z: 1}\n"
                          "  m_Material: {fileID: 13400000, guid: 7e570000000000000000000000000009, type: 2}\n");
        }
        unity_sources s;
        PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
        PURR_CHECK(has(text_of(&s, "Assets/Crate1.prefab"), "friction = 0.1") && says(said, stills[i][1]));
        unity_sources_free(&s);
    }
    free(assets);
    free(root);
}

// Sleep Threshold is every dynamic body's, where the project changed it: the speed a body falls asleep below in Unity by it
PURR_TEST(unity_own_physics_sleep_threshold)
{
    static const struct { const char *threshold, *body, *settings; } cases[] = {
        {"0.005", "", NULL},
        {"0.02", "", NULL}, // (0.02 m/s in Unity, which the package's own is above already)
        {"0.5", "", "Box3D.BodySettings { sleepSpeed = 0.1 };\n"},
        {"0.00005", "", "Box3D.BodySettings { sleepSpeed = 0.001 };\n"},
        {"0", "", "Box3D.BodySettings { sleeping = false };\n"},
        {"0.5", "  m_Constraints: 4\n", "Box3D.BodySettings { lockPositionY = true, sleepSpeed = 0.1 };\n"},
        {"0.5", "  m_IsKinematic: 1\n", NULL},
    };
    char *root = scratch("sleeps"), *assets = path_join(root, "Assets");
    static char said[4096];
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.85f2\n");
    put(root, "Assets/Game.purr", "scene Main { }\n");
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        char file[1024];
        snprintf(file, sizeof file, "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n--- !u!55 &1\nPhysicsManager:\n  m_ObjectHideFlags: 0\n"
                                    "  m_SleepThreshold: %s\n", cases[i].threshold);
        put(root, "ProjectSettings/DynamicsManager.asset", file);
        snprintf(file, sizeof file, "--- !u!114 &103\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                                    "  m_Script: {fileID: 11500000, guid: " PURR_RIGIDBODY_GUID ", type: 3}\n  m_Mass: 1\n%s"
                                    "--- !u!65 &104\nBoxCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Size: {x: 1, y: 1, z: 1}\n",
                 cases[i].body);
        unitys_prefab(root, "Crate", "5ee9000000000000000000000000f001", "  - component: {fileID: 103}\n  - component: {fileID: 104}\n", file);
        unity_sources s;
        PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
        const char *crate = text_of(&s, "Assets/Crate.prefab");
        PURR_CHECK(has(crate, "Box3D.Body {") && says(said, ""));
        PURR_CHECK(cases[i].settings ? has(crate, cases[i].settings) : lacks(crate, "BodySettings"));
        unity_sources_free(&s);
    }
    free(assets);
    free(root);
}

// The page of the match's settings (Project Settings > PurrNet Cheetah > Match), as the editor saves it
#define MATCH_HEAD "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!114 &1\nMonoBehaviour:\n  m_ObjectHideFlags: 61\n  m_Name: \n"

// The bake's source of that page in the project at `root`, the caller's to free, or NULL; `read` is whether it baked
static char *match_of(const char *root, char *said, const size_t capacity, bool *read)
{
    char *assets = path_join(root, "Assets"), *out = NULL;
    unity_sources s;
    *read = bake_saying(assets, NULL, 0, &s, said, capacity);
    const char *text = *read ? text_of(&s, UNITY_MATCH_PATH) : NULL;
    if (text) {
        const size_t n = strlen(text) + 1;
        out = malloc(n);
        if (out) memcpy(out, text, n);
    }
    if (*read) unity_sources_free(&s);
    free(assets);
    return out;
}

// Whether that page as `body` gives purrc `expected` (NULL: no source), with `warns` said and nothing else
static bool match_gives(const char *root, const char *body, const char *expected, const char *warns)
{
    static char said[4096];
    bool read;
    put(root, UNITY_MATCH_PATH, body);
    char *text = match_of(root, said, sizeof said, &read);
    const bool same = read && says(said, warns) && (expected ? text && says(text, expected) : text == NULL);
    if (!expected && text) printf("    a source of defaults:\n%s\n", text);
    free(text);
    return same;
}

// Each setting is on the line the file has it on, where purrc says what's wrong with it. A default isn't written, so a
// game that sets nothing there is the simulation it was
PURR_TEST(unity_match_settings_page)
{
    char *root = scratch("match");
    put(root, "Assets/Game.purr", "scene Main { }\n");
    static const char all[] = MATCH_HEAD "  maxPlayers: 8\n  timeout: 10\n  hostMigration: 1\n  propagateOwnership: 0\n"
                              "  maxRewind: 0.25\n  prediction: 0\n  predictionRange: 40.5\n  earlyInputs: 0\n"
                              "  authenticator: SteamAuth\n";
    // No Unity project: the page isn't one
    PURR_CHECK(match_gives(root, all, NULL, ""));
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.85f2\n");
    PURR_CHECK(match_gives(root, all, "settings {\n\n\n\n\n\n maxPlayers = 8;\n timeout = 10;\n hostMigration = true;\n"
                                      " propagateOwnership = false;\n maxRewind = 0.25;\n\n predictionRange = 40.5;\n"
                                      " earlyInputs = false;\n\n}\n", ""));
    // As Windows' line ends have it, which a checkout may give the file
    PURR_CHECK(match_gives(root, MATCH_HEAD "  maxPlayers: 8\r\n  hostMigration: 0\r\n",
                           "settings {\n\n\n\n\n\n maxPlayers = 8;\n\n}\n", ""));
    // The defaults, and the authenticator alone, which is no setting of the simulation's
    PURR_CHECK(match_gives(root, MATCH_HEAD "  maxPlayers: 16\n  timeout: 5\n  hostMigration: 0\n  propagateOwnership: 1\n"
                                 "  maxRewind: 0\n  prediction: 0\n  predictionRange: 0\n  earlyInputs: 1\n  lateJoiners: 0\n  lateJoinLimit: 20\n  authenticator: \n", NULL, ""));
    PURR_CHECK(match_gives(root, MATCH_HEAD "  maxPlayers: 16\n  authenticator: Game.SteamAuth\n", NULL, ""));
    // The range and early inputs are Rollback's: the page greys them out with the others
    PURR_CHECK(match_gives(root, MATCH_HEAD "  prediction: 2\n  predictionRange: 40\n  earlyInputs: 0\n",
                           "settings {\n\n\n\n\n\n prediction = Prediction.Owned;\n\n\n}\n", ""));
    // ...as the limit is Checked's
    PURR_CHECK(match_gives(root, MATCH_HEAD "  lateJoiners: 0\n  lateJoinLimit: 60\n",
                           "settings {\n\n\n\n\n\n\n lateJoinLimit = 60;\n}\n", ""));
    PURR_CHECK(match_gives(root, MATCH_HEAD "  lateJoiners: 1\n  lateJoinLimit: 60\n",
                           "settings {\n\n\n\n\n\n lateJoiners = LateJoiners.AlwaysChecked;\n\n}\n", ""));
    PURR_CHECK(match_gives(root, MATCH_HEAD "  lateJoiners: 2\n  lateJoinLimit: 20\n",
                           "settings {\n\n\n\n\n\n lateJoiners = LateJoiners.NeverChecked;\n\n}\n", ""));
    // What isn't a setting's value goes to purrc as it is, which refuses it at that line
    PURR_CHECK(match_gives(root, MATCH_HEAD "  maxPlayers: many\n  hostMigration: 3\n  prediction: 7\n",
                           "settings {\n\n\n\n\n\n maxPlayers = many;\n hostMigration = 3;\n prediction = 7;\n}\n", ""));
    free(root);
}

// [assembly: Settings] is all of the game's settings, whatever it leaves out: the page then gives nothing, and what it
// still holds is said. A file that can't be read is an error, as its settings may be who can join, unless the page
// isn't used
PURR_TEST(unity_match_settings_in_code)
{
    char *root = scratch("match_code");
    put(root, "Assets/Game.purr", "scene Main { }\n");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.85f2\n");
    static const char one[] = MATCH_HEAD "  maxPlayers: 8\n  timeout: 5\n";
    static const char two[] = MATCH_HEAD "  maxPlayers: 8\n  authenticator: SteamAuth\n";
    static const char conflict[] = MATCH_HEAD "<<<<<<< HEAD\n  maxPlayers: 8\n=======\n  maxPlayers: 4\n>>>>>>> theirs\n";
    // A block anywhere in an assembly's lowered C#, at its start too, and an empty one, which an attribute with an
    // authenticator alone is
    static const char *const blocks[] = {"settings\n{\n    title = \"Arena\";\n}\n", "component A { }\n\nsettings\n{\n}\n"};
    for (int i = 0; i < 2; i++) {
        put(root, UNITY_CSHARP_FOLDER "Game.purr", blocks[i]);
        PURR_CHECK(match_gives(root, one, NULL, "ProjectSettings/PurrCheetahMatch.asset: warning: Max players in Project "
            "Settings > PurrNet Cheetah > Match does nothing, because the game sets its settings in code. Set it in "
            "`[assembly: Settings(...)]`, or press Clear on that page\n"));
        PURR_CHECK(match_gives(root, two, NULL, "ProjectSettings/PurrCheetahMatch.asset: warning: Max players, "
            "Authenticator in Project Settings > PurrNet Cheetah > Match do nothing, because the game sets its settings in "
            "code. Set them in `[assembly: Settings(...)]`, or press Clear on that page\n"));
        PURR_CHECK(match_gives(root, MATCH_HEAD "  maxPlayers: 16\n", NULL, ""));
        PURR_CHECK(match_gives(root, conflict, NULL, ""));
    }
    // A type of the game's whose name ends so is no block
    put(root, UNITY_CSHARP_FOLDER "Game.purr", "component mysettings\n{\n    int speed;\n}\n");
    PURR_CHECK(match_gives(root, one, "settings {\n\n\n\n\n\n maxPlayers = 8;\n\n}\n", ""));
    static char said[4096];
    bool read;
    put(root, UNITY_MATCH_PATH, conflict);
    PURR_CHECK(match_of(root, said, sizeof said, &read) == NULL && !read);
    PURR_CHECK(says(said, "ProjectSettings/PurrCheetahMatch.asset: error: this file has merge conflict markers, so the build "
                          "can't tell the match's settings (Project Settings > PurrNet Cheetah > Match). Resolve the "
                          "conflict and build again\n"));
    free(root);
}

static void report(void *user, const char *where, const int line, const char *message, const char *note)
{
    (void)user;
    printf("    %s:%d: %s (%s)\n", where, line, message, note ? note : "");
}

// Box3D in a Unity project's build with no line of purr.packages: it's added where a prefab, a scene or the game's C#
// uses Unity's physics, once, and not where the game lists it already, by its name or as a package of its own
PURR_TEST(unity_own_physics_box3d_without_a_line)
{
    const char *names[3];
    // The fixture has both physics: Box2D for its 2D object
    PURR_CHECK(unity_physics_packages(PROJECT "/Assets", names) == 2 && strcmp(names[0], "box3d") == 0
               && strcmp(names[1], "box2d") == 0);
    PURR_CHECK(unity_physics_packages(PURR_UNITY_FIXTURE, names) == 0); // Prefabs of PurrEntity alone

    char *root = scratch("packages");
    put(root, "installed/box3d/" PACKAGES_FILE, "package Box3D\n");
    put(root, "installed/box2d/" PACKAGES_FILE, "package Box2D\n");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.85f2\n");
    put(root, "Assets/Game.purr", "scene Main { }\n");
    char *installed = path_join(root, "installed");
    char *assets = path_join(root, "Assets/");
    packages_set_builtin_folder(installed);
    PURR_CHECK(unity_physics_packages(assets, names) == 0);
    game_packages g;
    PURR_CHECK(packages_resolve(assets, &g, NULL, report, NULL));
    PURR_CHECK(g.count == 0);
    packages_free(&g);
    // The lowered C# of a game that writes Rigidbody code names Box3D
    char *lowered = path_join(root, UNITY_CSHARP_FOLDER "Game.purr");
    put(root, UNITY_CSHARP_FOLDER "Game.purr", "system Push(mut Box3D.Body body) { }\n");
    PURR_CHECK(packages_resolve(assets, &g, NULL, report, NULL));
    PURR_CHECK(g.count == 1 && strcmp(g.items[0].name, "Box3D") == 0);
    packages_free(&g);
    // ...and that of one whose code alone is about 2D colliders (Physics2D.IgnoreLayerCollision), before any scene has one
    put(root, UNITY_CSHARP_FOLDER "Game.purr", "void Meet(mut UnityEngine.Physics2DStatics statics) { }\n");
    PURR_CHECK(packages_resolve(assets, &g, NULL, report, NULL));
    PURR_CHECK(g.count == 1 && strcmp(g.items[0].name, "Box2D") == 0);
    packages_free(&g);
    // ...or a scene's Rigidbody asks for it, whose Purr isn't made yet
    remove(lowered);
    free(lowered);
    names[0] = "box3d";
    packages_set_unity_builtins(names, 1);
    PURR_CHECK(packages_resolve(assets, &g, NULL, report, NULL));
    PURR_CHECK(g.count == 1 && strcmp(g.items[0].name, "Box3D") == 0);
    packages_free(&g);
    // Listed by the game already: once
    put(root, "Assets/" PACKAGES_FILE, "box3d\n");
    PURR_CHECK(packages_resolve(assets, &g, NULL, report, NULL));
    PURR_CHECK(g.count == 1 && g.file.count == 1);
    packages_free(&g);
    // A Box3D of the project's own, a folder of Assets: that one, and not purr's
    put(root, "Assets/" PACKAGES_FILE, "");
    put(root, "Assets/Physics/" PACKAGES_FILE, "package Box3D\n");
    PURR_CHECK(packages_resolve(assets, &g, NULL, report, NULL));
    PURR_CHECK(g.count == 1 && !g.items[0].line->builtin);
    packages_free(&g);
    // Set by the build for its own resolve alone (build.c): another resolve adds nothing
    packages_set_unity_builtins(NULL, 0);
    char *own = path_join(root, "Assets/Physics");
    sys_remove_tree(own);
    free(own);
    PURR_CHECK(packages_resolve(assets, &g, NULL, report, NULL));
    PURR_CHECK(g.count == 0);
    packages_free(&g);
    packages_set_builtin_folder(NULL);
    free(assets);
    free(installed);
    free(root);
}

// A ConfigurableJoint's drives (joint_drives), the package's beside it with Unity's numbers: on a hinge toward Target
// Rotation's turn about its axis and Target Angular Velocity; on a slider toward Target Position and Target Velocity; on a
// ball joint toward Target Rotation, its twist by Angular X Drive and its swing by Angular YZ Drive (Slerp Drive both, in
// Slerp mode). Each target turned about (Unity's is the connected body's from the object's) but with Swap Bodies. A
// Maximum Force and a damper alone are held to; a weld's drives are said; a drive with a Maximum Force of none drives
// nothing, as Unity's. A game whose code reaches a drive (jointsDriven) has every ConfigurableJoint carry them as Unity
// has them, and a drive for the code to set
PURR_TEST(unity_own_physics_joints_configurable_drives)
{
    char *root = scratch("drives");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Kicker\", \"class\": \"Game.Kicker\", "
        "\"file\": \"Assets/Scripts/Kicker.cs\", \"line\": 4, \"fields\": [], \"requires\": [\"Box3D.Body\"], "
        "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": [], \"jointsDriven\": true}\n");
    put(root, "Assets/Scripts/Kicker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
#define DRIVEN_JOINT(id, motions, more)                                                                                  \
    "--- !u!114 &" id "\n" PURR_CONFIGURABLE_JOINT_YAML "  m_GameObject: {fileID: 100}\n  m_ConnectedBody: {fileID: 0}\n"          \
    "  m_Anchor: {x: 0, y: 0, z: 0}\n  m_Axis: {x: 1, y: 0, z: 0}\n  m_SecondaryAxis: {x: 0, y: 1, z: 0}\n" motions more
#define DRIVEN_BODY                                                                                                    \
    "--- !u!114 &103\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 1\n"                                         \
    "--- !u!135 &104\nSphereCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"                                \
    "  m_Radius: 0.5\n  m_Center: {x: 0, y: 0, z: 0}\n"
#define HINGE_X "  m_XMotion: 0\n  m_YMotion: 0\n  m_ZMotion: 0\n  m_AngularXMotion: 2\n  m_AngularYMotion: 0\n  m_AngularZMotion: 0\n"
#define SLIDER_X "  m_XMotion: 2\n  m_YMotion: 0\n  m_ZMotion: 0\n  m_AngularXMotion: 0\n  m_AngularYMotion: 0\n  m_AngularZMotion: 0\n"
#define BALL "  m_XMotion: 0\n  m_YMotion: 0\n  m_ZMotion: 0\n  m_AngularXMotion: 2\n  m_AngularYMotion: 2\n  m_AngularZMotion: 2\n"
#define WELD "  m_XMotion: 0\n  m_YMotion: 0\n  m_ZMotion: 0\n  m_AngularXMotion: 0\n  m_AngularYMotion: 0\n  m_AngularZMotion: 0\n"
    static const char driven[] = DRIVEN_BODY
        // A hinge driven to a turn of 30 degrees about x, the Inspector's Target Rotation (0.2588, 0, 0, 0.9659)
        DRIVEN_JOINT("105", HINGE_X, "  m_TargetRotation: {x: 0.25881905, y: 0, z: 0, w: 0.9659258}\n"
                     "  m_AngularXDrive:\n    serializedVersion: 4\n    positionSpring: 20\n    positionDamper: 3\n"
                     "    maximumForce: 3.4028233e+38\n    useAcceleration: 0\n")
        // A slider driven to half a meter along x
        DRIVEN_JOINT("106", SLIDER_X, "  m_TargetPosition: {x: 0.5, y: 0, z: 0}\n"
                     "  m_XDrive:\n    serializedVersion: 4\n    positionSpring: 50\n    positionDamper: 10\n"
                     "    maximumForce: 3.4028233e+38\n    useAcceleration: 0\n")
        // A hinge whose damper alone drives it at 2 radians a second, up to 1000 newton meters
        DRIVEN_JOINT("107", HINGE_X, "  m_TargetAngularVelocity: {x: 2, y: 0, z: 0}\n"
                     "  m_AngularXDrive:\n    serializedVersion: 4\n    positionSpring: 0\n    positionDamper: 50\n"
                     "    maximumForce: 1000\n    useAcceleration: 0\n")
        // A ball joint in Slerp mode driven to a turn of 30 degrees about y
        DRIVEN_JOINT("108", BALL, "  m_TargetRotation: {x: 0, y: 0.25881905, z: 0, w: 0.9659258}\n  m_RotationDriveMode: 1\n"
                     "  m_SlerpDrive:\n    serializedVersion: 4\n    positionSpring: 20\n    positionDamper: 3\n"
                     "    maximumForce: 3.4028233e+38\n    useAcceleration: 0\n");
    kicker_prefab(root, "Driven", "7e570000000000000000000000000007",
                  "  - component: {fileID: 103}\n  - component: {fileID: 104}\n  - component: {fileID: 105}\n"
                  "  - component: {fileID: 106}\n  - component: {fileID: 107}\n  - component: {fileID: 108}\n",
                  driven);
    static const char said_joints[] = DRIVEN_BODY
        // A weld with a drive: said
        DRIVEN_JOINT("105", WELD, "  m_XDrive:\n    positionSpring: 50\n    positionDamper: 0\n    maximumForce: 3.4028233e+38\n")
        // A ball joint in X and YZ mode whose X drive isn't its YZ one, the YZ one's spring 1000 newton meters at the most
        DRIVEN_JOINT("106", BALL, "  m_AngularXDrive:\n    positionSpring: 5\n    positionDamper: 0\n    maximumForce: 3.4028233e+38\n"
                     "  m_AngularYZDrive:\n    positionSpring: 20\n    positionDamper: 0\n    maximumForce: 1000\n")
        // Swap Bodies: the same hinge's turn of 30 degrees the object's, as it is; Configured In World Space said
        DRIVEN_JOINT("107", HINGE_X, "  m_TargetRotation: {x: 0.25881905, y: 0, z: 0, w: 0.9659258}\n  m_SwapBodies: 1\n"
                     "  m_ConfiguredInWorldSpace: 1\n"
                     "  m_AngularXDrive:\n    positionSpring: 20\n    positionDamper: 0\n    maximumForce: 3.4028233e+38\n")
        // A Maximum Force of none, and a damper with nothing to push toward
        DRIVEN_JOINT("108", SLIDER_X, "  m_XDrive:\n    positionSpring: 50\n    positionDamper: 10\n    maximumForce: 0\n")
        DRIVEN_JOINT("109", HINGE_X, "  m_AngularXDrive:\n    positionSpring: 0\n    positionDamper: 10\n    maximumForce: 3.4028233e+38\n");
#undef DRIVEN_JOINT
#undef DRIVEN_BODY
#undef HINGE_X
#undef SLIDER_X
#undef BALL
#undef WELD
    kicker_prefab(root, "Said", "7e570000000000000000000000000008",
                  "  - component: {fileID: 103}\n  - component: {fileID: 104}\n  - component: {fileID: 105}\n"
                  "  - component: {fileID: 106}\n  - component: {fileID: 107}\n  - component: {fileID: 108}\n"
                  "  - component: {fileID: 109}\n",
                  said_joints);
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[16384];
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    const char *drives = text_of(&s, "Assets/Driven.prefab"), *saying = text_of(&s, "Assets/Said.prefab");
    // The hinge's target -30 degrees
    PURR_CHECK(has(drives, "Box3D.RevoluteJoint { targetAngle = -0.523598799 };\n        Box3D.JointDrive { stiffness = 20, damping = 3 };\n"));
    PURR_CHECK(has(drives, "UnityJointDriven { angularXDrive = UnityJointDrive { positionSpring = 20, positionDamper = 3, maximumForce = 3.40282347e+38 }, "
                           "targetRotation = quaternion(0.258819056, 0, 0, 0.965925823) };\n"));
    // The slider's half a meter the other way
    PURR_CHECK(has(drives, "Box3D.PrismaticJoint { targetTranslation = -0.5 };\n        Box3D.JointDrive { stiffness = 50, damping = 10 };\n"));
    PURR_CHECK(has(drives, "UnityJointDriven { xDrive = UnityJointDrive { positionSpring = 50, positionDamper = 10, maximumForce = 3.40282347e+38 }, "
                           "targetPosition = float3(0.5, 0, 0) };\n"));
    // The damper alone: toward -2 radians a second
    PURR_CHECK(has(drives, "Box3D.RevoluteJoint;\n        Box3D.JointDrive { damping = 50, maxForce = 1000, speed = -2 };\n"));
    PURR_CHECK(has(drives, "UnityJointDriven { angularXDrive = UnityJointDrive { positionDamper = 50, maximumForce = 1000 }, targetAngularVelocity = float3(2, 0, 0) };\n"));
    // The ball's turn of -30 about Unity's y, Box3D's x in its frame
    PURR_CHECK(has(drives, "Box3D.SphericalJoint { targetRotation = quaternion(-0.258819056, 0, 0, 0.965925823) };\n"
                           "        Box3D.JointDrive { stiffness = 20, damping = 3, twistStiffness = 20, twistDamping = 3 };\n"));
    PURR_CHECK(has(drives, "UnityJointDriven { mode = 1, slerpDrive = UnityJointDrive { positionSpring = 20, positionDamper = 3, maximumForce = 3.40282347e+38 }, "
                           "targetRotation = quaternion(0, 0.258819056, 0, 0.965925823) };\n"));
    PURR_CHECK(lacks(said, "Driven.prefab"));
    // A weld's drive said; the ball's X drive its twist and its YZ one its swing, 1000 at the most
    PURR_CHECK(has(saying, "        Box3D.WeldJoint;\n        UnityJointDriven { xDrive = UnityJointDrive { positionSpring = 50, maximumForce = 3.40282347e+38 } };\n"));
    PURR_CHECK(has(said, "so in the simulation: its drives are ignored, because its motions make it a weld and only a hinge, "
                         "slider or ball joint can have drives. "));
    PURR_CHECK(has(saying, "Box3D.SphericalJoint;\n        Box3D.JointDrive { stiffness = 20, maxForce = 1000, twistStiffness = 5 };\n"));
    PURR_CHECK(lacks(said, "Maximum Force"));
    // Swap Bodies: the hinge turned to 30 degrees, as it is
    PURR_CHECK(has(saying, "Box3D.RevoluteJoint { targetAngle = 0.523598799 };\n        Box3D.JointDrive { stiffness = 20 };\n"));
    PURR_CHECK(has(saying, "targetRotation = quaternion(0.258819056, 0, 0, 0.965925823), swapped = true };\n"));
    PURR_CHECK(lacks(said, "Swap Bodies"));
    PURR_CHECK(has(said, "so in the simulation: Configured In World Space is ignored, so its drives' targets use the "
                         "joint's own axes. "));
    // A Maximum Force of none: nothing pulls; a damper alone damps
    PURR_CHECK(has(saying, "        Box3D.PrismaticJoint;\n        Box3D.JointDrive;\n        UnityJointDriven { xDrive = UnityJointDrive { positionSpring = 50, positionDamper = 10, maximumForce = 0 } };\n"));
    PURR_CHECK(has(saying, "        Box3D.RevoluteJoint;\n        Box3D.JointDrive { damping = 10 };\n        UnityJointDriven { angularXDrive = UnityJointDrive { positionDamper = 10, maximumForce = 3.40282347e+38 } };\n"));
    PURR_CHECK(times(said, "warning") == 2);
    PURR_CHECK(lacks(said, "error"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// PurrRigidbody and PurrCharacterController opt their Box3D.Body into rewind history via m_Rewind: 1;
// PurrCharacterController bakes into Box3D.Body (kinematic) + Box3D.CharacterController with all controller settings.
PURR_TEST(unity_own_physics_rewind_and_purr_character_controller)
{
    char *root = scratch("rewind3d");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": ["
        "{\"name\": \"Kicker\", \"class\": \"Game.Kicker\", \"file\": \"Assets/Scripts/Kicker.cs\", \"line\": 4, "
        "\"fields\": [], \"requires\": [\"Box3D.Body\"], \"methods\": [], \"commands\": []},"
        "{\"name\": \"Walker\", \"class\": \"Game.Walker\", \"file\": \"Assets/Scripts/Walker.cs\", \"line\": 4, "
        "\"fields\": [], \"requires\": [\"Box3D.CharacterController\", \"Box3D.Capsule\", \"Box3D.CollisionFilter\"], \"methods\": [], \"commands\": []}"
        "], \"shapes\": [], \"enums\": []}\n");
    put(root, "Assets/Scripts/Kicker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    put(root, "Assets/Scripts/Walker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
    kicker_prefab(root, "Target", "7e570000000000000000000000000091",
                  "  - component: {fileID: 103}\n  - component: {fileID: 104}\n",
                  "--- !u!114 &103\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 1\n  m_Rewind: 1\n"
                  "--- !u!65 &104\nBoxCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                  "  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n");
    kicker_prefab(root, "Plain", "7e570000000000000000000000000092",
                  "  - component: {fileID: 103}\n  - component: {fileID: 104}\n",
                  "--- !u!114 &103\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 1\n  m_Rewind: 0\n"
                  "--- !u!65 &104\nBoxCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                  "  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n");
    put(root, "Assets/Walker.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n  - component: {fileID: 103}\n"
        "  m_Name: Walker\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
        "--- !u!114 &102\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
        "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000beef, type: 3}\n"
        "--- !u!114 &103\n" PURR_CHARACTER_CONTROLLER_YAML "  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
        "  m_SlopeLimit: 50\n  m_StepOffset: 0.25\n  m_SkinWidth: 0.05\n  m_MinMoveDistance: 0.002\n"
        "  m_Center: {x: 0, y: 0.9, z: 0}\n  m_Radius: 0.4\n  m_Height: 1.8\n  m_DetectCollisions: 0\n  m_Rewind: 1\n");
    put(root, "Assets/Walker.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000093\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    const char *target = text_of(&s, "Assets/Target.prefab");
    const char *plain = text_of(&s, "Assets/Plain.prefab");
    const char *walker = text_of(&s, "Assets/Walker.prefab");
    PURR_CHECK(has(target, "Box3D.Body { angularDamping = 0.05, rewind = true, mass = 1 };\n"));
    PURR_CHECK(has(plain, "Box3D.Body { angularDamping = 0.05, mass = 1 };\n"));
    PURR_CHECK(lacks(plain, "rewind"));
    PURR_CHECK(has(walker, "Box3D.Body { type = Box3D.BodyType.Kinematic, rewind = true };\n"));
    PURR_CHECK(has(walker, "Box3D.Capsule { radius = 0.4, height = 1.8, offset = float3(0, 0.9, 0) };\n"));
    PURR_CHECK(has(walker, "Box3D.CharacterController { slopeLimit = 50, stepOffset = 0.25, skinWidth = 0.05, minMoveDistance = 0.002, detectCollisions = false };\n"));
    PURR_CHECK(lacks(said, "warning"));
    PURR_CHECK(lacks(said, "error"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A simulated class whose code keeps its own object across scene loads (`DontDestroyOnLoad(gameObject)`: its facts
// say `keeps`, Lowerer.Identity.Statics.cs, KeepsKey) on an object that isn't at the top of its scene or its prefab:
// Unity keeps only an object at the top, and the match too, so the bake says it at the object, with the object above
// it, the C# line and what to do (an error). At the top of either it is fine.
PURR_TEST(unity_kept_object_not_at_the_top)
{
    char *root = scratch("keeps");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Switcher\", \"class\": \"Game.Switcher\", "
        "\"file\": \"Assets/Scripts/Switcher.cs\", \"line\": 4, \"fields\": [], \"requires\": [], "
        "\"keeps\": { \"file\": \"Assets/Scripts/Switcher.cs\", \"line\": 9 }, \"methods\": [], \"commands\": []}], "
        "\"shapes\": [], \"enums\": []}\n");
    put(root, "Assets/Scripts/Switcher.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    // The class on the root of one prefab, and under the root of another; the same two in a scene
#define KEPT_HEAD "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
#define KEPT_TOP(children, father)                                                                                                 \
    "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  m_Name: Managers\n  m_IsActive: 1\n" \
    "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"          \
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:" children "\n"            \
    "  m_Father: {fileID: 0}\n"                                                                                         \
    "--- !u!1 &200\nGameObject:\n  m_Component:\n  - component: {fileID: 201}\n  - component: {fileID: 202}\n"           \
    "  m_Name: Score\n  m_IsActive: 1\n"                                                                                \
    "--- !u!4 &201\nTransform:\n  m_GameObject: {fileID: 200}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"          \
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n"                     \
    "  m_Father: {fileID: " father "}\n"                                                                                \
    "--- !u!114 &202\nMonoBehaviour:\n  m_GameObject: {fileID: 200}\n  m_Enabled: 1\n"                                  \
    "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000cafe, type: 3}\n"
    put(root, "Assets/Nested.prefab", KEPT_HEAD KEPT_TOP("\n  - {fileID: 201}", "101"));
    put(root, "Assets/Nested.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000001\n");
    put(root, "Assets/Level.unity", KEPT_HEAD KEPT_TOP("\n  - {fileID: 201}", "101"));
    put(root, "Assets/Level.unity.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000002\n");
    kicker_prefab(root, "Top", "7e570000000000000000000000000003", "", "");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_CHECK(!bake_saying(assets, NULL, 0, &s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Nested.prefab: error: Score (\"Score\") has Switcher, whose code calls "
                         "DontDestroyOnLoad(gameObject) (Assets/Scripts/Switcher.cs:9), but the object isn't at the top of its "
                         "prefab: it is under Managers (\"\"). Only an object at the top is kept across scene loads, in "
                         "Unity and in the match. Call transform.SetParent(null) before it, or move Score to the top of "
                         "the prefab\n"));
    PURR_CHECK(has(said, "Assets/Level.unity: error: Score (\"Managers/Score\") has Switcher, whose code calls "
                         "DontDestroyOnLoad(gameObject) (Assets/Scripts/Switcher.cs:9), but the object isn't at the top of "
                         "its scene: it is under Managers (\"Managers\"). Only an object at the top is kept across scene "
                         "loads, in Unity and in the match. Call transform.SetParent(null) before it, or move Score to "
                         "the top of the scene\n"));
    PURR_CHECK(lacks(said, "Top"));
    unity_sources_free(&s);
    // ...and at the top of the scene, and with the nested prefab gone: nothing to say
    put(root, "Assets/Level.unity", KEPT_HEAD KEPT_TOP(" []", "0"));
    char *path = path_join(root, "Assets/Nested.prefab");
    sys_remove_tree(path);
    free(path);
    PURR_CHECK(bake_saying(assets, NULL, 0, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "DontDestroyOnLoad"));
    const char *declared = text_of(&s, UNITY_SOURCE_PATH);
    PURR_REQUIRE(declared != NULL);
    PURR_CHECK(has(declared, "[SceneContainer] component SceneContainer { }"));
    PURR_CHECK(has(declared, "Spawn(UnityEngine.SceneContents.Level, UnityEngine.SceneContainer { });"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// ...and one whose code takes it out from under its parent (the facts' `leavesParent`), which can be at the top by then:
// nothing to say of it, and the map has it among those of the scene that the match can have without the scene. The match
// has its parent too, a plain object, to know whether it left it yet. The class
// that keeps the object and the one that takes it out can each be the object's own or one it inherits from
PURR_TEST(unity_kept_object_that_leaves_its_parent)
{
    static const char keeps[] = "\"keeps\": { \"file\": \"Assets/Scripts/Keeper.cs\", \"line\": 9 }, ";
    static const char leaves[] = "\"leavesParent\": true, \"taken\": true, ";
    const struct { const char *keeper[2], *own[2]; bool fine; } cases[] = {
        {{"", ""}, {keeps, leaves}, true},
        {{keeps, leaves}, {"", ""}, true},
        {{keeps, ""}, {"", leaves}, true},
        {{keeps, ""}, {"", ""}, false},
    };
    char *root = scratch("leaves");
    put(root, "Assets/Scripts/Keeper.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
    put(root, "Assets/Scripts/Switcher.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    put(root, "Assets/Nested.prefab", KEPT_HEAD KEPT_TOP("\n  - {fileID: 201}", "101"));
    put(root, "Assets/Nested.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000001\n");
    put(root, "Assets/Level.unity", KEPT_HEAD KEPT_TOP("\n  - {fileID: 201}", "101"));
    put(root, "Assets/Level.unity.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000002\n");
    char *assets = path_join(root, "Assets");
    for (int k = 0; k < 4; k++) {
        char facts[2048];
        snprintf(facts, sizeof facts,
                 "{\"version\": 1, \"assembly\": \"Game\", \"identities\": ["
                 "{\"name\": \"Keeper\", \"class\": \"Game.Keeper\", \"file\": \"Assets/Scripts/Keeper.cs\", \"line\": 4, "
                 "\"fields\": [], \"requires\": [], %s%s\"methods\": [], \"commands\": []}, "
                 "{\"name\": \"Switcher\", \"class\": \"Game.Switcher\", \"base\": \"Keeper\", "
                 "\"file\": \"Assets/Scripts/Switcher.cs\", \"line\": 4, "
                 "\"fields\": [], \"requires\": [], %s%s\"methods\": [], \"commands\": []}], "
                 "\"shapes\": [], \"enums\": []}\n",
                 cases[k].keeper[0], cases[k].keeper[1], cases[k].own[0], cases[k].own[1]);
        put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
        unity_sources s;
        static char said[8192];
        PURR_CHECK(bake_saying(assets, NULL, 0, &s, said, sizeof said) == cases[k].fine);
        if (cases[k].fine) {
            PURR_CHECK(lacks(said, "DontDestroyOnLoad"));
            PURR_CHECK(s.map && has(s.map, "\"nodes\": [\"\", \"Managers\", \"Managers/Score\"], \"carried\": [2], \"plain\": [1]"));
        } else {
            PURR_CHECK(has(said, "Score (\"Managers/Score\") has Switcher, whose code calls DontDestroyOnLoad(gameObject) "
                                 "(Assets/Scripts/Keeper.cs:9)"));
        }
        unity_sources_free(&s);
    }
#undef KEPT_TOP
#undef KEPT_HEAD
    free(assets);
    free(root);
}
