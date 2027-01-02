// Unity's own Rigidbody2D and 2D colliders baked into the simulation's 2D physics (unity_physics2d.inc), from a project
// Unity 6000.0.85f2 saved (tests/unity_own_physics2d: MakeFixture.cs.txt made it, its project settings as that script
// left them, and CrateOlder.prefab as 2022.3.62f2 saved it): what each object becomes, what the bake says it can't
// carry and of which object, Physics 2D's gravity read from the project's settings, and Box2D in the build without a
// line of purr.packages. unity-shapes.txt is what Unity's own 2D physics made of each collider and each body's mass:
// the shapes below are held to it, each check saying which of its lines it is.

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
#include <sys/utime.h>
#define test_dup _dup
#define test_dup2 _dup2
#define test_fileno _fileno
#define test_close _close
#define test_utime _utime
#define test_utimbuf _utimbuf
#else
#include <unistd.h>
#include <utime.h>
#define test_dup dup
#define test_dup2 dup2
#define test_fileno fileno
#define test_close close
#define test_utime utime
#define test_utimbuf utimbuf
#endif

#define PROJECT PURR_UNITY_OWN_PHYSICS2D_FIXTURE "/project"

static const unity_package box2d[] = {{PURR_BOX2D_PACKAGE, "Box2D"}};

static const char *text_of(const unity_sources *s, const char *path)
{
    for (int i = 0; i < s->count; i++) {
        if (strcmp(s->items[i].path, path) == 0) return s->items[i].text;
    }
    return NULL;
}

// Whether the bake's text of `path` is what tests/unity_own_physics2d/expected has for it (the path and ".txt"),
// saying how it isn't. With PURR_UNITY_EXPECTED_UPDATE in the environment the file is written from the bake's text
// instead, for its difference to be read through before it's kept.
static bool reads_as_expected(const unity_sources *s, const char *path)
{
    char file[512];
    snprintf(file, sizeof file, PURR_UNITY_OWN_PHYSICS2D_FIXTURE "/expected/%s.txt", path);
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


// The yard (MakeFixture.cs.txt says what each object is) as the simulation's 2D physics: an object with a Rigidbody2D
// is an entity with a Box2D.Body, kinematic, static or dynamic, and a 2D collider with none on it or above it is
// scenery, a static body; each collider a shape where Unity's 2D physics has it on its body, a child's on the body
// above it a part of that body; and each body's mass Unity's, by its shapes' densities. The whole text is the
// expected file's; the lines below are the ones each would catch a fault of by itself, each with the line of
// unity-shapes.txt it is held to.
PURR_TEST(unity_own_physics2d_baked)
{
    unity_sources s;
    static char said[16384];
    PURR_REQUIRE(bake_saying(PROJECT "/Assets", box2d, 1, &s, said, sizeof said));
    PURR_CHECK(reads_as_expected(&s, "Assets/Fixture/Yard2D.unity"));
    PURR_CHECK(reads_as_expected(&s, "Assets/Fixture/Crate.prefab"));
    PURR_CHECK(reads_as_expected(&s, "Assets/Fixture/Shapes2D.unity"));
    PURR_CHECK(reads_as_expected(&s, "Assets/Fixture/Joints2D.unity"));
    PURR_CHECK(reads_as_expected(&s, UNITY_PROJECT_PATH));
    const char *yard = text_of(&s, "Assets/Fixture/Yard2D.unity");
    // The floor, scaled (20, 1), with nothing under it: a static body where Unity has it in the world, no Transform,
    // its box by the scale and Unity's default friction, 0.4 (Box2D's own is 0.6). Unity: "Floor BoxCollider2D 1:
    // none friction 0.4 bounce 0 | Polygon 0 10 -1 10 0 -10 0 -10 -1"
    PURR_CHECK(has(yard, "    entity Floor // Floor\n    {\n        UnityEngine.Source { asset = 4, node = 1 };\n"
                         "        Box2D.Body { type = Box2D.BodyType.Static, position = float2(0, -0.5) };\n"
                         "        Box2D.Box { size = float2(20, 1), friction = 0.4 };\n"));
    // A ramp turned 30 degrees, its box's center half a meter up its own y: the static body turned, the box on it.
    // Unity: "Ramp ... | Polygon 0 6.43301249 0.25000003 5.93301249 1.11602545 5.066987 0.6160253 5.56698751 -0.25000003",
    // a box whose center is (5.75, 0.433), (6, 0) and half a meter up a turn of 30 degrees
    PURR_CHECK(has(yard, "        Box2D.Body { type = Box2D.BodyType.Static, position = float2(6, 0), angle = 0.523598786 };\n"
                         "        Box2D.Box { offset = float2(0, 0.5), friction = 0.4 };\n"));
    // A trigger zone: a sensor
    PURR_CHECK(has(yard, "        Box2D.Body { type = Box2D.BodyType.Static, position = float2(-3, 1) };\n"
                         "        Box2D.Box { friction = 0.4, sensor = true };\n"));
    // Scenery of two circles: its Transform kept, for the second's part. Unity: "Twin CircleCollider2D 1: none ... |
    // Circle 0.5 -6 0.5", "Twin CircleCollider2D 2: none ... | Circle 0.5 -6 1.5"
    PURR_CHECK(has(yard, "        Box2D.Body { type = Box2D.BodyType.Static };\n        Box2D.Circle { friction = 0.4 };\n"
                         "        entity CircleCollider2D_2 // Twin's second CircleCollider2D\n        {\n"
                         "            offered Transform { localPosition = float3(0, 0, 0), localRotation = quaternion(0, 0, 0, 1), "
                         "localScale = float3(1, 1, 1) };\n"
                         "            Box2D.Part;\n            Box2D.Circle { offset = float2(0, 1), friction = 0.4 };\n"
                         "        }\n"));
    // Scenery turned half a turn about y, its box's offset (1, 0) mirrored: Unity's "Mirror BoxCollider2D 1: none ... |
    // Polygon 0 8.5 0.5 8.5 1.5 7.5 1.5 7.5 0.5", a box at (8, 1), said nothing of
    PURR_CHECK(has(yard, "        Box2D.Body { type = Box2D.BodyType.Static, position = float2(9, 1) };\n"
                         "        Box2D.Box { offset = float2(-1, 0), friction = 0.4 };\n"));
    // A ball scaled (2, 3) of 2 kilograms, which falls: its circle's radius by the larger scale, its center by the
    // scale, its damping Unity's, none about, and a density that makes it 2 kilograms. Unity: "Ball CircleCollider2D
    // 1: Ball ... | Circle 1.5 0 0.75", "Ball Rigidbody2D 1: mass 2 ..."
    PURR_CHECK(has(yard, "        offered Transform { localPosition = float3(0, 4, 0), localRotation = quaternion(0, 0, 0, 1), "
                         "localScale = float3(2, 3, 1) };\n"
                         "        Box2D.Body { linearDamping = 0.5 };\n"
                         "        Box2D.Circle { radius = 1.5, offset = float2(0, 0.75), density = 0.282942121, friction = 0.4 };\n"));
    // Kinematic, and a body of Unity's Static type: Box2D's two kinds
    PURR_CHECK(has(yard, "        Box2D.Body { type = Box2D.BodyType.Kinematic, angularDamping = 0.05 };\n"
                         "        Box2D.Box { size = float2(4, 0.5), density = 0.5, friction = 0.4 };\n"));
    PURR_CHECK(has(yard, "        Box2D.Body { type = Box2D.BodyType.Static, angularDamping = 0.05 };\n        Box2D.Box { friction = 0.4 };\n"));
    // A vertical capsule (1, 3) with no gravity and Continuous collision: Box2D's capsule between its ends, a bullet.
    // Unity: "Floater CapsuleCollider2D 1: Floater ... | Capsule 0.5 0 -1 0 1", "mass 1"
    PURR_CHECK(has(yard, "        Box2D.Body { gravityScale = 0, angularDamping = 0.05, bullet = true };\n"
                         "        Box2D.Capsule { a = float2(0, -1), b = float2(0, 1), density = 0.3590151, friction = 0.4 };\n"));
    // A horizontal capsule (3, 1) on an object scaled (2, 1): six long, one wide. Unity: "Pill CapsuleCollider2D 1:
    // Pill ... | Capsule 0.5 -2.5 0 2.5 0"
    PURR_CHECK(has(yard, "        Box2D.Capsule { a = float2(-2.5, 0), b = float2(2.5, 0), density = 0.17284895, friction = 0.4 };\n"));
    // A cart of 4 kilograms, its colliders on its children parts of its body where Unity has them: a wheel, a fin
    // turned 30 degrees (a polygon: Box2D's box doesn't turn on its body), a trigger bell that weighs nothing. Its
    // shapes' one density, 4 kilograms over their areas: Unity's "Cart Rigidbody2D 1: mass 4 inertia 0.9493493
    // center 0.0703081638 0.0013071429", which those areas and that density make. Unity's fin: "Polygon 0 0.336602569
    // 0.116987318 -0.163397491 0.9830127 -0.336602569 0.883012652 0.163397491 0.016987294"
    PURR_CHECK(has(yard, "        Box2D.Body { angularDamping = 0.05 };\n        Box2D.Box { density = 2.86461223, friction = 0.4 };\n"));
    PURR_CHECK(has(yard, "            Box2D.Part;\n"
                         "            Box2D.Circle { radius = 0.25, offset = float2(0.5, -0.5), density = 2.86461223, friction = 0.4 };\n"));
    PURR_CHECK(has(yard, "            Box2D.Polygon { points = [float2(0.336602569, 0.116987318), float2(-0.163397506, 0.983012676), "
                         "float2(-0.336602569, 0.883012652), float2(0.163397506, 0.0169873033)], density = 2.86461223, friction = 0.4 };\n"));
    PURR_CHECK(has(yard, "            Box2D.Circle { radius = 0.2, offset = float2(-0.5, 0), density = 0, friction = 0.4, sensor = true };\n"));
    // The crate prefab's instance, of 5 kilograms where the prefab's is 3
    PURR_CHECK(has(yard, "        Box2D.Body { linearDamping = 0.25, angularDamping = 0.5 };\n"
                         "        Box2D.Box { size = float2(1, 2), density = 2.5, friction = 0.4 };\n"));
    // Sleeping Mode and Constraints: Start Asleep, Never Sleep, Freeze Rotation
    PURR_CHECK(has(yard, "        Box2D.Body { angularDamping = 0.05, asleep = true };\n"));
    PURR_CHECK(has(yard, "        Box2D.Body { angularDamping = 0.05, sleepSpeed = 0 };\n"));
    PURR_CHECK(has(yard, "        Box2D.Body { angularDamping = 0.05, fixedRotation = true };\n"));
    // A box with an Edge Radius: a rounded polygon, the radius unscaled, weighing as its box alone does in Unity
    // ("Pebble BoxCollider2D 1: Pebble ... | Polygon 0.1 0.25 -0.25 0.25 0.25 -0.25 0.25 -0.25 -0.25")
    PURR_CHECK(has(yard, "        Box2D.Polygon { points = [float2(0.25, -0.25), float2(0.25, 0.25), float2(-0.25, 0.25), "
                         "float2(-0.25, -0.25)], radius = 0.1, density = 2.04264289, friction = 0.4 };\n"));
    // Auto Mass: each collider's own Density. Unity: "Heavy Rigidbody2D 1: mass 3.78539824 ..." (3 of the box, the
    // circle's pi / 4)
    PURR_CHECK(has(yard, "        Box2D.Box { density = 3, friction = 0.4 };\n        Box2D.Circle { offset = float2(1, 0), friction = 0.4 };\n"));
    // A mass of 10 over a box of density 3 and a circle of 1: spread as their densities say. Unity: "Lopsided
    // Rigidbody2D 1: mass 10 inertia 3.22454262 center 0.207481 0", Heavy's center and its inertia scaled to 10
    PURR_CHECK(has(yard, "        Box2D.Box { density = 7.92519009, friction = 0.4 };\n"
                         "        Box2D.Circle { offset = float2(1, 0), density = 2.64173003, friction = 0.4 };\n"));
    // A body whose only collider is a trigger: the trigger carries its 2 kilograms
    PURR_CHECK(has(yard, "        Box2D.Circle { density = 2.54647909, friction = 0.4, sensor = true };\n"));
    // A static L of a PolygonCollider2D: two convex pieces, Unity's own ("Statue PolygonCollider2D 1: none ... | Polygon
    // 0 -15 1 -15 3 -16 3 -16 0 | Polygon 0 -13 0 -13 1 -15 1 -16 0"), the second a part of the scenery's body
    PURR_CHECK(has(yard, "        Box2D.Body { type = Box2D.BodyType.Static };\n"
                         "        Box2D.Polygon { points = [float2(0, 0), float2(3, 0), float2(3, 1), float2(1, 1)], friction = 0.4 };\n"
                         "        entity PolygonCollider2D_1_2 // Statue's first PolygonCollider2D, its second piece\n"));
    PURR_CHECK(has(yard, "            Box2D.Polygon { points = [float2(0, 0), float2(1, 1), float2(1, 3), float2(0, 3)], friction = 0.4 };\n"));
    // What isn't the simulation's is no entity of it: the debris Unity keeps (UnityOnlyPhysics, and its shard under
    // it), the inactive object, the disabled collider
    static const char *const not_entities[] = {"Debris", "Shard", "Asleep", "entity Off"};
    for (size_t i = 0; i < sizeof not_entities / sizeof not_entities[0]; i++) PURR_CHECK(lacks(yard, not_entities[i]));
    // A door on a HingeJoint2D to the world at its middle: hinged, as Unity's is (unity_own_physics2d_joints)
    PURR_CHECK(has(yard, "        entity HingeJoint2D // Door's first HingeJoint2D\n        {\n"
                         "            offered Transform { localPosition = float3(0, 0, 0), localRotation = quaternion(0, 0, 0, 1), localScale = float3(1, 1, 1) };\n"
                         "            Box2D.Body { type = Box2D.BodyType.Static };\n"
                         "            Box2D.Joint { a = Door, b = this };\n            Box2D.RevoluteJoint;\n"));
    // The body Unity doesn't simulate is one that's paused, with its circle, which code can put back in
    // (`rb.simulated = true`); and Freeze Position X is the body's lock along x
    PURR_CHECK(has(yard, "        Box2D.Body { angularDamping = 0.05, paused = true };\n"
                         "        Box2D.Circle { density = 1.27323954, friction = 0.4 };\n"));
    PURR_CHECK(has(yard, "        Box2D.Body { angularDamping = 0.05, lockPositionX = true };\n"));
    // A body with no collider weighs its Mass by itself, as Unity's does (Lonely's 4: Box2D would give it none)
    PURR_CHECK(has(yard, "        Box2D.Body { angularDamping = 0.05 };\n        Box2D.Weight { mass = 4 };\n    }\n"));
    // What the bake can't carry yet is said by its object, with what to do
    PURR_CHECK(has(said, "Assets/Fixture/Yard2D.unity: warning: Turned (\"Turned\") has a PurrRigidbody2D on an "
                         "object rotated around X or Y, which is lost once the body moves, because 2D bodies only "
                         "rotate around Z. Use SpriteRenderer's Flip, or rotate a child object\n"));
    // ...and nothing else: what Unity does the simulation does
    static const char *const quiet[] = {"Floor", "Ramp", "Zone", "Twin", "Mirror", "Ball", "Platform (", "Floater", "Anchor",
                                        "Cart", "Wheel", "Fin", "Bell", "Crate", "Sleepy", "Restless", "Upright", "Pebble",
                                        "Heavy", "Pill", "Lopsided", "Wisp", "Debris", "Shard", "Ghost", "Asleep", "Off",
                                        "Rail", "Statue", "Door", "Lonely", "error"};
    for (size_t i = 0; i < sizeof quiet / sizeof quiet[0]; i++) PURR_CHECK(lacks(said, quiet[i]));
    // The project's settings: Physics 2D's gravity (0, -12) with a bounce threshold of 2
    const char *settings = text_of(&s, UNITY_PROJECT_PATH);
    PURR_CHECK(lacks(settings, "tickRate")); // Fixed Timestep is 0.025 there, and is Unity's own physics' alone
    PURR_CHECK(has(settings, "    event(EarlySpawned) ProjectPhysics2D(with Main, mut Box2D.Physics physics)\n    {\n"
                             "        physics.gravity = float2(0, -12);\n        physics.bounceSpeed = 2;\n        physics.engineTurnLimit = 360;\n"));
    PURR_CHECK(lacks(settings, "Box3D"));
    unity_sources_free(&s);
}

// The shapes a platformer has next (Shapes2D.unity: MakeFixture.cs.txt's MakeShapes says what each object is), each
// held to the line of unity-shapes.txt it is: a PolygonCollider2D's paths cut into convex pieces of at most eight
// corners, a path inside another a hole; an EdgeCollider2D's points a segment between each two, a capsule with an Edge
// Radius, weighing nothing; and each collider's PhysicsMaterial2D, its own or its Rigidbody2D's, as its friction and
// bounce. The whole text is the expected file's (unity_own_physics2d_baked).
PURR_TEST(unity_own_physics2d_shapes)
{
    unity_sources s;
    static char said[16384];
    PURR_REQUIRE(bake_saying(PROJECT "/Assets", box2d, 1, &s, said, sizeof said));
    const char *shapes = text_of(&s, "Assets/Fixture/Shapes2D.unity");
    // An L: Unity's two pieces, "Ell PolygonCollider2D 1: none ... | Polygon 0 1 1 1 3 0 3 0 0 | Polygon 0 3 0 3 1 1 1 0 0"
    PURR_CHECK(has(shapes, "        Box2D.Polygon { points = [float2(0, 0), float2(3, 0), float2(3, 1), float2(1, 1)], friction = 0.4 };\n"
                           "        entity PolygonCollider2D_1_2 // Ell's first PolygonCollider2D, its second piece\n"));
    // Two paths, each a piece: "Pair ... | Polygon 0 7 0 7 1 6 1 6 0 | Polygon 0 9 0 9 1 8 1 8 0", the object at (6, 0)
    PURR_CHECK(has(shapes, "        Box2D.Polygon { points = [float2(0, 1), float2(0, 0), float2(1, 0), float2(1, 1)], friction = 0.4 };\n"));
    PURR_CHECK(has(shapes, "            Box2D.Polygon { points = [float2(2, 1), float2(2, 0), float2(3, 0), float2(3, 1)], friction = 0.4 };\n"));
    // A square of 4 with a square hole of 2: Unity's four pieces round the hole, "Frame ... | Polygon 0 11 1 11 3 10 4
    // 10 0 | Polygon 0 14 4 10 4 11 3 13 3 | Polygon 0 14 0 14 4 13 3 13 1 | Polygon 0 14 0 13 1 11 1 10 0", at (10, 0)
    PURR_CHECK(has(shapes, "        Box2D.Polygon { points = [float2(3, 1), float2(4, 0), float2(4, 4), float2(3, 3)], friction = 0.4 };\n"));
    PURR_CHECK(has(shapes, "            Box2D.Polygon { points = [float2(4, 0), float2(3, 1), float2(1, 1), float2(0, 0)], friction = 0.4 };\n"));
    PURR_CHECK(has(shapes, "            Box2D.Polygon { points = [float2(3, 3), float2(4, 4), float2(0, 4), float2(1, 3)], friction = 0.4 };\n"));
    PURR_CHECK(has(shapes, "            Box2D.Polygon { points = [float2(0, 0), float2(1, 1), float2(1, 3), float2(0, 4)], friction = 0.4 };\n"));
    PURR_CHECK(lacks(shapes, "PolygonCollider2D_1_5 // Frame's"));
    // A twelve-sided wheel: two pieces, of eight corners and six, as Unity's ("Wheel ... | Polygon 0 17 1 ... (six
    // points) | Polygon 0 16.5 0.133974552 ... (eight)")
    PURR_CHECK(has(shapes, "        Box2D.Polygon { points = [float2(0.866025567, -0.499999762), float2(1, 0), float2(0.866025388, 0.5), "
                           "float2(0.49999997, 0.866025448), float2(0, 1), float2(-0.50000006, 0.866025388), "
                           "float2(-0.866025388, 0.50000006), float2(-1, 0)], friction = 0.4 };\n"
                           "        entity PolygonCollider2D_1_2 // Wheel's first PolygonCollider2D, its second piece\n"));
    // A dynamic L of 2 kilograms, turned 20 degrees and scaled (1.5, 1), its points offset by (-0.5, -0.5): Unity's
    // pieces on its body, "Block ... | Polygon 0 2.25 -0.49999994 2.25 0 0 0 -0.75 -0.5 | Polygon 0 0 0 0 1.5
    // -0.75000006 1.5 -0.75 -0.5", and 2 kilograms over their 2.625 square meters ("Block Rigidbody2D 1: mass 2")
    PURR_CHECK(has(shapes, "        Box2D.Polygon { points = [float2(-0.75, -0.5), float2(2.25, -0.49999994), float2(2.25, 0), "
                           "float2(0, 0)], density = 0.761904753, friction = 0.4 };\n"));
    PURR_CHECK(has(shapes, "            Box2D.Polygon { points = [float2(-0.75, -0.5), float2(0, 0), float2(0, 1.5), "
                           "float2(-0.75000006, 1.5)], density = 0.761904753, friction = 0.4 };\n"));
    // Auto Mass and a Density of 2: each piece's own ("Spinner Rigidbody2D 1: mass 6", the wheel's 3 square meters)
    PURR_CHECK(has(shapes, "float2(-0.866025388, 0.50000006), float2(-1, 0)], density = 2, friction = 0.4 };\n"));
    // An edge of four points: three segments, two parts of the body (Unity's "Ground EdgeCollider2D 1: none ... |
    // Edges 0 25 0 30 -1 35 0 38 2", the object at (30, 0))
    PURR_CHECK(has(shapes, "        Box2D.Segment { a = float2(-5, 0), b = float2(0, -1), friction = 0.4 };\n"
                           "        entity EdgeCollider2D_1_2 // Ground's first EdgeCollider2D, its second piece\n"));
    PURR_CHECK(has(shapes, "            Box2D.Segment { a = float2(0, -1), b = float2(5, 0), friction = 0.4 };\n"));
    PURR_CHECK(has(shapes, "            Box2D.Segment { a = float2(5, 0), b = float2(8, 2), friction = 0.4 };\n"));
    // An Edge Radius of 0.2: capsules ("Rounded EdgeCollider2D 1: ... | Edges 0.2 30 6 32 6 32 8")
    PURR_CHECK(has(shapes, "        Box2D.Capsule { a = float2(0, 0), b = float2(2, 0), radius = 0.2, friction = 0.4 };\n"));
    PURR_CHECK(has(shapes, "            Box2D.Capsule { a = float2(2, 0), b = float2(2, 2), radius = 0.2, friction = 0.4 };\n"));
    // An edge on a body of 3 kilograms beside a box: the box weighs them all, the edge nothing ("Stick Rigidbody2D 1:
    // mass 3 inertia 0.5", the box's own)
    PURR_CHECK(has(shapes, "        Box2D.Box { density = 3, friction = 0.4 };\n"
                           "        Box2D.Segment { a = float2(0.5, 0), b = float2(2, 0), friction = 0.4 };\n"));
    // Materials: the collider's own ("Bouncer ... friction 0.1 bounce 0.8"), its Rigidbody2D's where it has none
    // ("Slider ... friction 0 bounce 0"), its own over its Rigidbody2D's ("Both ... friction 0.1 bounce 0.8"), and one
    // that combines friction by Minimum and bounciness by Average, and mixes so (Mixing) ("Oddity ... friction 0.9 bounce 0.5")
    PURR_CHECK(has(shapes, "        Box2D.Circle { density = 1.27323954, friction = 0.1, bounce = 0.8 };\n"));
    PURR_CHECK(has(shapes, "        Box2D.Box { friction = 0 };\n"));
    PURR_CHECK(has(shapes, "        Box2D.Box { friction = 0.1, bounce = 0.8 };\n"));
    PURR_CHECK(has(shapes, "        Box2D.Body { type = Box2D.BodyType.Static, position = float2(46, 0) };\n"
                           "        Box2D.Box { friction = 0.9, bounce = 0.5 };\n"
                           "        Box2D.Mixing { friction = Box2D.Mix.Minimum, bounce = Box2D.Mix.Average };\n"));
    // A one-way platform as Unity adds one (a PlatformEffector2D whose Surface Arc is 180 and whose sides, a degree
    // each, have no friction or bounce), its collider Used By Effector: the box with Box2D's OneWay, nothing said of it
    PURR_CHECK(has(shapes, "        Box2D.Body { type = Box2D.BodyType.Static, position = float2(50, 2) };\n"
                           "        Box2D.Box { size = float2(4, 0.5), friction = 0.4 };\n"
                           "        Box2D.OneWay { sideArc = 0.0174532925, sideFriction = false, sideBounce = false };\n"));
    PURR_CHECK(lacks(said, "OneWay (\"OneWay\")"));
    // One turned a quarter (Rotational Offset 90: one-way to its left) with a Surface Arc of 160, its sides of 10 degrees
    // with friction and no bounce: its box, Used By Effector, one-way; its circle, not, a part with no OneWay, solid
    // from every side, said so. With Use One Way Grouping, its effector's number; and a Collider Mask of Default alone,
    // where its layer meets every layer, its filter's
    PURR_CHECK(has(shapes, "        Box2D.Box { size = float2(4, 0.5), friction = 0.4 };\n"
                           "        Box2D.CollisionFilter { category = 0x100000001, mask = 0x100000001 };\n"
                           "        Box2D.OneWay { angle = 1.57079633, arc = 2.7925268, sideArc = 0.174532925, sideBounce = false, group = 1 };\n"
                           "        entity CircleCollider2D_1 // Grouped's first CircleCollider2D\n"));
    PURR_CHECK(has(shapes, "            Box2D.Part;\n"
                           "            Box2D.Circle { radius = 2, offset = float2(0, 1), friction = 0.4 };\n"
                           "        }\n"));
    PURR_CHECK(lacks(said, "has a PlatformEffector2D"));
    PURR_CHECK(has(said, "Assets/Fixture/Shapes2D.unity: warning: Grouped (\"Grouped\") has a CircleCollider2D that "
                         "isn't Used By Effector beside a PlatformEffector2D, so it's solid from every side. Turn on "
                         "Used By Effector to make it one-way\n"));
    // An area effector: its trigger baked, the effector said with what the game's code writes in its place
    PURR_CHECK(has(shapes, "        Box2D.Body { type = Box2D.BodyType.Static, position = float2(62, 2) };\n"
                           "        Box2D.Box { size = float2(4, 0.5), friction = 0.4, sensor = true };\n"));
    PURR_CHECK(has(said, "Assets/Fixture/Shapes2D.unity: warning: Wind (\"Wind\") has an AreaEffector2D, which isn't "
                         "supported yet, so it has no effect. Instead, add other.gameObject to a List<GameObject> in "
                         "OnTriggerEnter2D, remove it in OnTriggerExit2D, and in a [Simulate] method AddForce on each "
                         "one's PurrRigidbody2D. Or add UnityOnlyPhysics to keep Unity's physics\n"));
    // ...and nothing else
    static const char *const quiet[] = {"Ell", "Pair", "Frame", "Wheel", "Block", "Spinner", "Ground", "Rounded", "Stick",
                                        "Bouncer", "Slider", "Both", "Oddity", "error"};
    for (size_t i = 0; i < sizeof quiet / sizeof quiet[0]; i++) PURR_CHECK(lacks(said, quiet[i]));
    unity_sources_free(&s);
}

// Unity's 2D joints (Joints2D.unity: the rigs of unity/Physics2D's Assets/Editor/Setup.cs as Unity 6000.0.85f2 saved
// them, and copies of some changed by hand, MakeFixture.cs.txt's last paragraph): each joint an entity under its
// object's, of the Box2D package's Joint and its type, the joint's own body `a` and what it's connected to `b`, or the
// joint's entity made a static body where Unity joins it to the world. The whole text is the expected file's
// (unity_own_physics2d_baked)
PURR_TEST(unity_own_physics2d_joints)
{
    unity_sources s;
    static char said[16384];
    PURR_REQUIRE(bake_saying(PROJECT "/Assets", box2d, 1, &s, said, sizeof said));
    const char *joints = text_of(&s, "Assets/Fixture/Joints2D.unity");
    // A hinge to the world at the bar's left end (Auto Configure Connected Anchor: where the anchor is as the scene
    // starts), the world a static body under the bar there, which the bar's Transform places
    PURR_CHECK(has(joints, "        entity HingeJoint2D // Swing's first HingeJoint2D\n        {\n"
                           "            offered Transform { localPosition = float3(-1, 0, 0), localRotation = quaternion(0, 0, 0, 1), localScale = float3(1, 1, 1) };\n"
                           "            Box2D.Body { type = Box2D.BodyType.Static };\n"
                           "            Box2D.Joint { a = Swing, b = this, anchorA = float2(-1, 0) };\n"
                           "            Box2D.RevoluteJoint;\n"));
    // Its limits, -10 to 30 degrees, and a motor of 90 degrees a second with a Maximum Motor Force of 1000, in radians
    PURR_CHECK(has(joints, "            Box2D.RevoluteJoint { enableLimit = true, lowerAngle = -0.174532925, upperAngle = 0.523598776 };\n"));
    PURR_CHECK(has(joints, "            Box2D.RevoluteJoint { enableMotor = true, motorSpeed = 1.57079633, maxMotorTorque = 1000 };\n"));
    // A DistanceJoint2D whose Connected Anchor is in the world (no Auto Configure): a static body there, in no Transform
    PURR_CHECK(has(joints, "            Box2D.Body { type = Box2D.BodyType.Static, position = float2(412, 8) };\n"
                           "            Box2D.Joint { a = Pendulum, b = this };\n"
                           "            Box2D.DistanceJoint { length = 2 };\n"));
    // Max Distance Only: a rope, slack up to its length
    PURR_CHECK(has(joints, "            Box2D.DistanceJoint { length = 3, enableSpring = true, enableLimit = true, maxLength = 3 };\n"));
    // A SpringJoint2D: a distance joint's spring, its Frequency and Damping Ratio as they are
    PURR_CHECK(has(joints, "            Box2D.DistanceJoint { length = 1, enableSpring = true, hertz = 2, dampingRatio = 0.5 };\n"));
    // A FixedJoint2D to another body: its anchor where the joint's is, on that body's frame
    PURR_CHECK(has(joints, "        entity FixedJoint2D // WeldedTo's first FixedJoint2D\n        {\n"
                           "            Box2D.Joint { a = WeldedTo, b = Welded, anchorB = float2(1.5, 0) };\n"
                           "            Box2D.WeldJoint;\n"));
    // ...with Enable Collision, the two bodies meet
    PURR_CHECK(has(joints, "            Box2D.Joint { a = Bumped, b = Welded, anchorB = float2(1.5, 0), collideConnected = true };\n"));
    // A SliderJoint2D along 60 degrees, limited to -2 to 0: both frames turned to it, the slide along their x
    PURR_CHECK(has(joints, "            Box2D.Joint { a = Slid, b = this, angleA = 1.04719755, angleB = 1.04719755 };\n"
                           "            Box2D.PrismaticJoint { enableLimit = true, lowerTranslation = -2, upperTranslation = 0 };\n"));
    // ...and the same on a body turned 90 degrees: its line is the body's 60, so the world's 150, as Unity's is; the
    // world's end is the joint's own body, turned with the object (Box2D.StartJointAtTransform), so its frame is 60 too
    PURR_CHECK(has(joints, "            Box2D.Joint { a = Slanted, b = this, angleA = 1.04719755, angleB = 1.04719755 };\n"));
    // A kinematic axle's WheelJoint2D, its wheel the connected body a meter under it: the suspension along 90 degrees,
    // Unity's default 2 hertz and 0.7, and the motor
    PURR_CHECK(has(joints, "            Box2D.Joint { a = Axle, b = Wheel, anchorA = float2(0, -1), angleA = 1.57079633, angleB = 1.57079633 };\n"
                           "            Box2D.WheelJoint { hertz = 2, dampingRatio = 0.7, enableMotor = true, motorSpeed = 3.14159265, maxMotorTorque = 1000 };\n"));
    // A FrictionJoint2D: a motor joint that drives toward no speed, of the Max Force and Max Torque
    PURR_CHECK(has(joints, "            Box2D.MotorJoint { maxVelocityForce = 5, maxVelocityTorque = 1 };\n"));
    // A FixedJoint2D of a Frequency at the box's edge: soft in its turn alone, its place held, as Unity's (Box2D 2's)
    PURR_CHECK(has(joints, "            Box2D.Joint { a = Soft, b = this, anchorA = float2(-0.25, 0) };\n"
                           "            Box2D.WeldJoint { angularHertz = 2, angularDampingRatio = 1 };\n"));
    // One turned off in the Inspector is there and holds nothing, for code to turn on
    PURR_CHECK(has(joints, "        entity HingeJoint2D // Off's first HingeJoint2D\n        {\n"
                           "            offered Transform { localPosition = float3(-1, 0, 0), localRotation = quaternion(0, 0, 0, 1), localScale = float3(1, 1, 1) };\n"
                           "            Box2D.Body { type = Box2D.BodyType.Static };\n"
                           "            Box2D.Joint { a = Off, b = this, anchorA = float2(-1, 0), enabled = false };\n"
                           "            Box2D.RevoluteJoint;\n"));
    // What isn't joined is no joint: a hinge to a body UnityOnlyPhysics keeps (Tethered, to Keeper), a TargetJoint2D,
    // a RelativeJoint2D; and Keeper, Unity's, is no entity
    static const char *const unjoined[] = {"HingeJoint2D // Tethered", "Joint2D // Targeted", "Joint2D // Held", "entity Keeper"};
    for (size_t i = 0; i < sizeof unjoined / sizeof unjoined[0]; i++) PURR_CHECK(lacks(joints, unjoined[i]));
    // Each said, with what to do, and what's joined but not as Unity has it
    PURR_CHECK(has(said, "Assets/Fixture/Joints2D.unity: warning: Tethered (\"Tethered\") has a PurrHingeJoint2D with "
                         "a Connected Rigid Body, Keeper, that has UnityOnlyPhysics, so it isn't joined. Add "
                         "UnityOnlyPhysics to this object too, or remove it from Keeper\n"));
    // A Break Force of 100, Break Action Destroy: the package breaks it past that (Box2D.Breakable), and nothing's said
    PURR_CHECK(has(joints, "            Box2D.Joint { a = Brittle, b = this, anchorA = float2(-1, 0) };\n"
                           "            Box2D.RevoluteJoint;\n"
                           "            Box2D.Breakable { breakForce = 100 };\n"));
    PURR_CHECK(has(joints, "            Box2D.RevoluteJoint { enableLimit = true, lowerAngle = -0.174532925, upperAngle = 3.11017673 };\n"));
    PURR_CHECK(has(said, "Assets/Fixture/Joints2D.unity: warning: Wide (\"Wide\") has a PurrHingeJoint2D with "
                         "unsupported settings, so in the simulation: limits are held at 178 degrees. Change these, "
                         "or add UnityOnlyPhysics to keep Unity's physics\n"));
    PURR_CHECK(has(said, "Assets/Fixture/Joints2D.unity: warning: Targeted (\"Targeted\") has a TargetJoint2D, which "
                         "isn't supported, so nothing pulls the body to its Target. In a [Simulate] method, use "
                         "rb.AddForce((target - rb.position) * pull - rb.linearVelocity * damping), or add "
                         "UnityOnlyPhysics to keep Unity's physics\n"));
    PURR_CHECK(has(said, "Assets/Fixture/Joints2D.unity: warning: Held (\"Held\") has a RelativeJoint2D, which isn't "
                         "supported, so the bodies aren't held at their offset. Use a PurrFixedJoint2D (its Frequency "
                         "makes it soft), or add UnityOnlyPhysics to keep Unity's physics\n"));
    // ...and nothing else
    static const char *const quiet[] = {"Swing", "Limited", "Spinner", "Pendulum", "Roped", "Sprung", "Welded", "WeldedTo",
                                        "Slid", "Slanted", "Axle", "Wheel", "Braked", "Soft", "Keeper (", "Off", "Bumped", "Brittle", "error"};
    for (size_t i = 0; i < sizeof quiet / sizeof quiet[0]; i++) PURR_CHECK(lacks(said, quiet[i]));
    unity_sources_free(&s);
}

// A prefab Unity 2022.3 saved, whose Rigidbody2D's dampings are m_LinearDrag and m_AngularDrag where 6000.0's are
// m_LinearDamping and m_AngularDamping (CrateOlder.prefab): the same body either way
PURR_TEST(unity_own_physics2d_saved_by_either_editor)
{
    unity_sources s;
    static char said[16384];
    PURR_REQUIRE(bake_saying(PROJECT "/Assets", box2d, 1, &s, said, sizeof said));
    static const char body[] = "    Box2D.Body { linearDamping = 0.25, angularDamping = 0.5 };\n"
                               "    Box2D.Box { size = float2(1, 2), density = 1.5, friction = 0.4 };\n";
    PURR_CHECK(has(text_of(&s, "Assets/Fixture/Crate.prefab"), body));
    PURR_CHECK(has(text_of(&s, "Assets/Fixture/CrateOlder.prefab"), body));
    unity_sources_free(&s);
}

// A build with no Box2D: what Unity's 2D physics components are on says so, at each object, and the bake fails
PURR_TEST(unity_own_physics2d_without_box2d)
{
    unity_sources s;
    static char said[16384];
    PURR_CHECK(!bake_saying(PROJECT "/Assets", NULL, 0, &s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Fixture/Yard2D.unity: error: Floor (\"Floor\") has a BoxCollider2D, but the build "
                         "has no Box2D package. Build with purr unity, which adds it, or run `purr add box2d`\n"));
    PURR_CHECK(has(said, "Assets/Fixture/Yard2D.unity: error: Ball (\"Ball\") has a PurrRigidbody2D, "));
    PURR_CHECK(has(said, "Assets/Fixture/Crate.prefab: error: Crate (\"\") has a PurrRigidbody2D, "));
    unity_sources_free(&s);
}

// Box2D in a Unity project's build with no line of purr.packages, where its prefabs and scenes have Unity's 2D physics
// and none of its 3D: Box2D alone
PURR_TEST(unity_own_physics2d_box2d_without_a_line)
{
    const char *names[3];
    PURR_CHECK(unity_physics_packages(PROJECT "/Assets", names) == 1 && strcmp(names[0], "box2d") == 0);
}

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
    char *root = path_join(PURR_UNITY_OWN_PHYSICS2D_SCRATCH, name);
    sys_remove_tree(root);
    sys_mkdirs(root);
    return root;
}

// A Rigidbody2D and a 2D joint of Unity's own are Unity's physics', and the match has none of them: Joints2D.unity,
// Yard2D.unity and the yard's Crate.prefab, whose bodies and joints are the package's (PurrRigidbody2D,
// PurrHingeJoint2D, PurrFixedJoint2D, PurrDistanceJoint2D, PurrSpringJoint2D, PurrSliderJoint2D, PurrWheelJoint2D,
// PurrFrictionJoint2D), bake to bodies and joints; with every one made Unity's own (unity_twins.h) no joint is baked
// and no body but the scenery's, which has no Rigidbody2D. And a prefab with a PurrRigidbody2D and nothing else of the
// simulation's is the simulation's for it, where one with a Rigidbody2D alone is none of the match's
PURR_TEST(unity_own_physics2d_unitys_own_bodies_and_joints_are_left_to_unity)
{
    static const char *const files[] = {"Joints2D.unity", "Yard2D.unity", "Crate.prefab"};
    static const char lone[] = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
                               "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 103}\n"
                               "  m_Name: Lone\n  m_IsActive: 1\n"
                               "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
                               "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n"
                               "  m_Father: {fileID: 0}\n"
                               "--- !u!114 &103\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                               "  m_BodyType: 1\n  m_Simulated: 1\n  m_Mass: 1\n  m_GravityScale: 1\n";
    for (int unitys = 0; unitys < 2; unitys++) {
        char *root = scratch(unitys ? "unitys" : "twins");
        int made = 0;
        for (int i = 0; i < 3; i++) {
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
        char *alone = unitys ? unity_as_unitys(lone, NULL) : NULL;
        put(root, "Assets/Lone.prefab", alone ? alone : lone);
        free(alone);
        put(root, "Assets/Lone.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000003\n");
        char *assets = path_join(root, "Assets");
        unity_sources s;
        static char said[32768];
        const bool read = bake_saying(assets, box2d, 1, &s, said, sizeof said);
        if (!read) printf("    the bake with %s failed, saying:\n%s\n", unitys ? "Unity's own" : "the package's", said);
        PURR_REQUIRE(read);
        const char *joints = text_of(&s, "Assets/Joints2D.unity"), *yard = text_of(&s, "Assets/Yard2D.unity");
        const char *alone_baked = text_of(&s, "Assets/Lone.prefab");
        PURR_REQUIRE(joints != NULL && yard != NULL);
        if (!unitys) {
            PURR_CHECK(has(joints, "Box2D.Joint {") && has(joints, "Box2D.Body") && has(yard, "Box2D.Body"));
            PURR_CHECK(alone_baked && has(alone_baked, "    Box2D.Body { type = Box2D.BodyType.Kinematic"));
        } else {
            PURR_CHECK(lacks(joints, "Joint {") && lacks(yard, "Joint {"));
            for (int i = 0; i < 2; i++) {
                // (each body left is the scenery's: a collider with no Rigidbody2D)
                const char *text = i ? yard : joints;
                for (const char *at = strstr(text, "Box2D.Body {"); at; at = strstr(at + 1, "Box2D.Body {")) {
                    const bool scenery = strncmp(at, "Box2D.Body { type = Box2D.BodyType.Static", 41) == 0;
                    if (!scenery) printf("    %s has, with Unity's own bodies: %.*s\n", files[i], (int)strcspn(at, "\n"), at);
                    PURR_CHECK(scenery);
                }
            }
            PURR_CHECK(!alone_baked || lacks(alone_baked, "Box2D.Body"));
        }
        unity_sources_free(&s);
        free(assets);
        free(root);
    }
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

#define UNITYS_RIGIDBODY_2D(type) "--- !u!50 &103\nRigidbody2D:\n  m_GameObject: {fileID: 100}\n  m_BodyType: " type "\n  m_Simulated: 1\n  m_Mass: 2\n"
#define UNITYS_BOX_2D "--- !u!61 &104\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Density: 1\n  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n  m_EdgeRadius: 0\n"
#define UNITYS_ENTITY "--- !u!114 &105\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: " PURR_UNITY_ENTITY_GUID ", type: 3}\n"
#define UNITYS_PURR_RIGIDBODY_2D "--- !u!114 &106\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 100}\n  m_BodyType: 0\n  m_Simulated: 1\n  m_Mass: 2\n"

// A Rigidbody2D of Unity's own keeps its object's physics Unity's: the match has no body of it and none of its
// colliders. Nothing is said of one on an object the match doesn't place, nor of a kinematic one on an entity; a body
// Unity's physics moves on an entity the match places is said, and so is an object with both bodies
PURR_TEST(unity_own_physics2d_a_rigidbody2d_of_unitys_own)
{
    char *root = scratch("unitys-own");
    static const char two[] = "  - component: {fileID: 103}\n  - component: {fileID: 104}\n";
    static const char entity[] = "  - component: {fileID: 103}\n  - component: {fileID: 104}\n  - component: {fileID: 105}\n";
    static const char both[] = "  - component: {fileID: 103}\n  - component: {fileID: 104}\n  - component: {fileID: 106}\n";
    unitys_prefab(root, "Debris", "7e570000000000000000000000000011", two, UNITYS_RIGIDBODY_2D("0") UNITYS_BOX_2D);
    unitys_prefab(root, "Placed", "7e570000000000000000000000000012", entity, UNITYS_RIGIDBODY_2D("0") UNITYS_BOX_2D UNITYS_ENTITY);
    unitys_prefab(root, "Shown", "7e570000000000000000000000000013", entity, UNITYS_RIGIDBODY_2D("1") UNITYS_BOX_2D UNITYS_ENTITY);
    unitys_prefab(root, "Doubled", "7e570000000000000000000000000014", both, UNITYS_RIGIDBODY_2D("0") UNITYS_BOX_2D UNITYS_PURR_RIGIDBODY_2D);
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "Debris") && lacks(said, "Shown") && lacks(said, "error"));
    PURR_CHECK(has(said, "Assets/Placed.prefab: warning: "));
    PURR_CHECK(has(said, " has a Rigidbody2D of Unity's own on a simulated object, so Unity and the match both move "
                         "it. Convert it to a PurrRigidbody2D (right-click the object > PurrNet Cheetah > Make "
                         "Bodies Simulated), or keep the Rigidbody2D for visuals only by making it Kinematic (its "
                         "Body Type)\n"));
    PURR_CHECK(has(said, "Assets/Doubled.prefab: warning: "));
    PURR_CHECK(has(said, " has a Rigidbody2D and a PurrRigidbody2D, so Unity's Rigidbody2D moves the object and the "
                         "PurrRigidbody2D is left out of the simulation. Remove the Rigidbody2D to simulate the body, "
                         "or the PurrRigidbody2D to keep Unity's physics\n"));
    static const char *const files[] = {"Assets/Debris.prefab", "Assets/Placed.prefab", "Assets/Shown.prefab", "Assets/Doubled.prefab"};
    for (int i = 0; i < 4; i++) {
        // (a prefab with nothing of the match's is no source at all)
        const char *text = text_of(&s, files[i]);
        PURR_CHECK(!text || lacks(text, "Box2D."));
    }
    PURR_CHECK(text_of(&s, "Assets/Placed.prefab") != NULL && text_of(&s, "Assets/Shown.prefab") != NULL);
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// How many times `what` is in the text
static int times(const char *in, const char *what)
{
    int count = 0;
    for (const char *at = in ? strstr(in, what) : NULL; at; at = strstr(at + 1, what)) count++;
    return count;
}

// A prefab's joints to its own root (unity_doll.h): in its own text, which code spawns, the root is `this.root`, as it has no
// name there; in a scene that has the prefab it is the object's name. All four joints are in both
PURR_TEST(unity_own_physics2d_joints_to_their_prefabs_root)
{
    char *root = scratch("doll");
    static const unity_doll doll = {PURR_RIGIDBODY_2D_YAML, PURR_HINGE_JOINT_2D_YAML, PURR_FIXED_JOINT_2D_YAML, "m_ConnectedRigidBody"};
    put(root, "Assets/Doll.prefab", doll_prefab(&doll));
    put(root, "Assets/Doll.prefab.meta", DOLL_META);
    put(root, "Assets/Shelf.unity", doll_scene);
    put(root, "Assets/Shelf.unity.meta", DOLL_SCENE_META);
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "Joint"));
    const char *prefab = text_of(&s, "Assets/Doll.prefab"), *scene = text_of(&s, "Assets/Shelf.unity");
    PURR_CHECK(has(prefab, "Box2D.Joint { a = this.root, b = Head, anchorB = float2(0, 1) };\n"));
    PURR_CHECK(has(prefab, "Box2D.Joint { a = Torso, b = this.root, anchorB = float2(0, -1) };\n"));
    PURR_CHECK(has(prefab, "Box2D.Joint { a = Torso.Arm, b = Torso, anchorB = float2(0, -1) };\n"));
    PURR_CHECK(has(prefab, "Box2D.Joint { a = Torso.Arm, b = this.root, anchorB = float2(0, -2) };\n"));
    PURR_CHECK(has(scene, "Box2D.Joint { a = Doll, b = Doll.Head, anchorB = float2(0, 1) };\n"));
    PURR_CHECK(has(scene, "Box2D.Joint { a = Doll.Torso, b = Doll, anchorB = float2(0, -1) };\n"));
    PURR_CHECK(has(scene, "Box2D.Joint { a = Doll.Torso.Arm, b = Doll.Torso, anchorB = float2(0, -1) };\n"));
    PURR_CHECK(has(scene, "Box2D.Joint { a = Doll.Torso.Arm, b = Doll, anchorB = float2(0, -2) };\n"));
    PURR_CHECK(times(prefab, "Box2D.Joint {") == 4 && times(scene, "Box2D.Joint {") == 4);
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A prefab of one object with the simulated class Kicker, whose C# reads GetComponent<Rigidbody2D>() (its facts need a
// Box2D.Body, Lowerer.Unity.Physics2D.cs), and `more`: Unity's documents of its other components, 103 on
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

// A Rigidbody2D of 2 kilograms with a box, Simulated or not
#define KICKER_BODY(simulated)                                                                                         \
    "--- !u!114 &103\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 100}\n  m_BodyType: 0\n  m_Simulated: " simulated "\n"    \
    "  m_UseAutoMass: 0\n  m_Mass: 2\n"                                                                                \
    "--- !u!61 &104\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Density: 1\n"                  \
    "  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n  m_EdgeRadius: 0\n"

// A simulated class whose C# reads its object's Rigidbody2D (GetComponent<Rigidbody2D>()) needs the Box2D.Body the
// simulation makes of it: an object with a PurrRigidbody2D has it, Simulated or not (a body that's paused, which the
// class's code can put back in: `rb.simulated = true`), one without is said with what to do, and so is one whose
// body is a Rigidbody2D of Unity's own
PURR_TEST(unity_own_physics2d_a_class_that_reads_its_rigidbody2d)
{
    char *root = scratch("needs");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Kicker\", \"class\": \"Game.Kicker\", "
        "\"file\": \"Assets/Scripts/Kicker.cs\", \"line\": 4, \"fields\": [], \"requires\": [\"Box2D.Body\"], "
        "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []}\n");
    put(root, "Assets/Scripts/Kicker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    static const char two[] = "  - component: {fileID: 103}\n  - component: {fileID: 104}\n";
    kicker_prefab(root, "Kicked", "7e570000000000000000000000000001", two, KICKER_BODY("1"));
    kicker_prefab(root, "Bare", "7e570000000000000000000000000002", "", "");
    kicker_prefab(root, "Off", "7e570000000000000000000000000003", two, KICKER_BODY("0"));
    // (a Rigidbody2D of Unity's own is Unity's physics', and no body of the match's)
    kicker_prefab(root, "Unitys", "7e570000000000000000000000000004", two,
                  "--- !u!50 &103\nRigidbody2D:\n  m_GameObject: {fileID: 100}\n  m_BodyType: 0\n  m_Simulated: 1\n  m_Mass: 2\n"
                  "--- !u!61 &104\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Density: 1\n"
                  "  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n  m_EdgeRadius: 0\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_CHECK(!bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "Kicked"));
    PURR_CHECK(has(said, "Assets/Bare.prefab: error: "));
    PURR_CHECK(has(said, " has Kicker, which needs a PurrRigidbody2D on the same object. Add a PurrRigidbody2D to it, "
                         "or open and save the prefab in Unity to add it\n"));
    PURR_CHECK(has(said, "Assets/Unitys.prefab: error: "));
    PURR_CHECK(has(said, " has Kicker, which needs a PurrRigidbody2D on the same object. The Rigidbody2D is Unity's "
                         "own. To convert it, right-click the object > PurrNet Cheetah > Make Bodies Simulated\n"));
    PURR_CHECK(lacks(said, "Off.prefab"));
    PURR_CHECK(lacks(said, "Box2D.Body"));
    unity_sources_free(&s);
    // ...and the same project without the two: the class's objects bake with the body their code reads
    char *path = path_join(root, "Assets/Bare.prefab");
    sys_remove_tree(path);
    free(path);
    path = path_join(root, "Assets/Unitys.prefab");
    sys_remove_tree(path);
    free(path);
    PURR_CHECK(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "error"));
    // (an Angular Damping of 0.05: Unity's own, where its file says none)
    PURR_CHECK(has(text_of(&s, "Assets/Kicked.prefab"), "    Kicker;\n    Box2D.Body { angularDamping = 0.05 };\n"
                                                        "    Box2D.Box { density = 2, friction = 0.4 };\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Off.prefab"), "    Kicker;\n    Box2D.Body { angularDamping = 0.05, paused = true };\n"
                                                     "    Box2D.Box { density = 2, friction = 0.4 };\n"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

static void kicker_facts(const char *root, const char *requires, const char *facts);

// A simulated class whose C# sends its object's Rigidbody2D to a place over a step (MovePosition) needs the
// Box2D.Target the package takes it there by: the bake writes it after the body on each object of the class that has a
// Rigidbody2D. One with none is said once, for the Rigidbody2D, which the class needs too: not for the Target. An
// object of a class that only reads its body has none (unity_own_physics2d_a_class_that_reads_its_rigidbody2d)
PURR_TEST(unity_own_physics2d_a_class_that_sends_its_rigidbody2d)
{
    char *root = scratch("sends");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Lift\", \"class\": \"Game.Lift\", "
        "\"file\": \"Assets/Scripts/Lift.cs\", \"line\": 4, \"fields\": [], \"requires\": [\"Box2D.Body\", \"Box2D.Target\"], "
        "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []}\n");
    put(root, "Assets/Scripts/Lift.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    static const char kinematic[] = "--- !u!114 &103\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 100}\n  m_BodyType: 1\n  m_Simulated: 1\n"
                                    "  m_AngularDamping: 0\n"
                                    "--- !u!61 &104\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Density: 1\n"
                                    "  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 4, y: 0.2}\n  m_EdgeRadius: 0\n";
    kicker_prefab(root, "Platform", "7e570000000000000000000000000001", "  - component: {fileID: 103}\n  - component: {fileID: 104}\n",
                  kinematic);
    kicker_prefab(root, "Bare", "7e570000000000000000000000000002", "", "");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_CHECK(!bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "Platform"));
    PURR_CHECK(has(said, "Assets/Bare.prefab: error: "));
    PURR_CHECK(has(said, " has Lift, which needs a PurrRigidbody2D on the same object. Add a PurrRigidbody2D to it, "
                         "or open and save the prefab in Unity to add it\n"));
    PURR_CHECK(lacks(said, "Target"));
    unity_sources_free(&s);
    // ...and without the bare one: the platform bakes with its Target
    char *path = path_join(root, "Assets/Bare.prefab");
    sys_remove_tree(path);
    free(path);
    PURR_CHECK(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "error"));
    const char *platform = text_of(&s, "Assets/Platform.prefab");
    if (!has(platform, "    Box2D.Body { type = Box2D.BodyType.Kinematic };\n    Box2D.Target;\n    Box2D.Box"))
        printf("    the platform baked as:\n%s\n", platform ? platform : "(nothing)");
    PURR_CHECK(has(platform, "    Box2D.Body { type = Box2D.BodyType.Kinematic };\n    Box2D.Target;\n    Box2D.Box"));
    unity_sources_free(&s);
    // ...and where any code sends another object's (the facts' "sendsEveryBody2D"): every PurrRigidbody2D's object has one
    static const char *const facts[] = {"", ",\n  \"sendsEveryBody2D\": true"};
    for (int i = 0; i < 2; i++) {
        kicker_facts(root, "", facts[i]);
        PURR_CHECK(bake_saying(assets, box2d, 1, &s, said, sizeof said));
        PURR_CHECK(has(text_of(&s, "Assets/Platform.prefab"), i ? "BodyType.Kinematic };\n    Box2D.Target;\n    Box2D.Box"
                                                                 : "BodyType.Kinematic };\n    Box2D.Box"));
        unity_sources_free(&s);
    }
    free(assets);
    free(root);
}

// The simulated class Kicker's facts, its C# needing `requires` (a JSON list's items), and the game's facts after
// ("weighsEveryBody2D" and the like, each with its comma before it)
static void kicker_facts(const char *root, const char *requires, const char *facts)
{
    char text[1024];
    snprintf(text, sizeof text,
             "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Kicker\", \"class\": \"Game.Kicker\", "
             "\"file\": \"Assets/Scripts/Kicker.cs\", \"line\": 4, \"fields\": [], \"requires\": [%s], "
             "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []%s}\n",
             requires, facts);
    char *path = path_join(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX);
    sys_remove_tree(path);
    free(path);
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, text);
    put(root, "Assets/Scripts/Kicker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
}

#define RUNNER_BODY(type) "--- !u!114 &103\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 100}\n  m_BodyType: " type "\n  m_Simulated: 1\n  m_AngularDamping: 0\n"
#define RUNNER_CIRCLE "--- !u!58 &104\nCircleCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Density: 1\n  m_Offset: {x: 0, y: 0}\n  m_Radius: 0.5\n"
#define RUNNER_CONTROLLER(settings) "--- !u!114 &105\n" PURR_CHARACTER_CONTROLLER_2D_YAML "  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n" settings

// A PurrCharacterController2D is the Box2D package's CharacterController on its PurrRigidbody2D's entity, with the Target
// it moves the body by: what the Inspector has isn't written where it's what the package starts as. A class whose code
// reaches one its object hasn't is said, and so is a body the controller can't move and one with nothing to walk on
PURR_TEST(unity_own_physics2d_a_character_controller)
{
    char *root = scratch("character");
    kicker_facts(root, "\"Box2D.CharacterController\"", "");
    static const char three[] = "  - component: {fileID: 103}\n  - component: {fileID: 104}\n  - component: {fileID: 105}\n";
    static const char two[] = "  - component: {fileID: 103}\n  - component: {fileID: 104}\n";
    static const char shapeless[] = "  - component: {fileID: 103}\n  - component: {fileID: 105}\n";
    kicker_prefab(root, "Plain", "7e570000000000000000000000000001", three,
                  RUNNER_BODY("1") RUNNER_CIRCLE RUNNER_CONTROLLER("  m_SlopeLimit: 45\n  m_StickSpeed: 5\n  m_GravityScale: 1\n"
                                                                   "  m_LayerMask:\n    serializedVersion: 2\n    m_Bits: 4294967295\n"));
    kicker_prefab(root, "Set", "7e570000000000000000000000000002", three,
                  RUNNER_BODY("1") RUNNER_CIRCLE RUNNER_CONTROLLER("  m_SlopeLimit: 60\n  m_StickSpeed: 7.5\n  m_GravityScale: 2\n"
                                                                   "  m_LayerMask:\n    serializedVersion: 2\n    m_Bits: 2147483649\n"));
    kicker_prefab(root, "Bare", "7e570000000000000000000000000003", two, RUNNER_BODY("1") RUNNER_CIRCLE);
    kicker_prefab(root, "Falls", "7e570000000000000000000000000004", three, RUNNER_BODY("0") RUNNER_CIRCLE RUNNER_CONTROLLER(""));
    kicker_prefab(root, "Shapeless", "7e570000000000000000000000000005", shapeless, RUNNER_BODY("1") RUNNER_CONTROLLER(""));
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_CHECK(!bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "Plain") && lacks(said, "Set.prefab"));
    PURR_CHECK(has(said, "Assets/Bare.prefab: error: "));
    PURR_CHECK(has(said, " has Kicker, which needs a PurrCharacterController2D on the same object. Add a PurrCharacterController2D "
                         "to it, or open and save the prefab in Unity to add it\n"));
    unity_sources_free(&s);
    char *path = path_join(root, "Assets/Bare.prefab");
    sys_remove_tree(path);
    free(path);
    PURR_CHECK(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "error") && lacks(said, "Plain") && lacks(said, "Set.prefab"));
    PURR_CHECK(has(said, " has a PurrCharacterController2D on a PurrRigidbody2D that isn't Kinematic, so physics moves it too. Set "
                         "the PurrRigidbody2D's Body Type to Kinematic\n"));
    PURR_CHECK(has(said, " has a PurrCharacterController2D and no Collider2D, so it falls through the ground. Add a "
                         "CapsuleCollider2D or a CircleCollider2D\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Plain.prefab"), "    Box2D.Body { type = Box2D.BodyType.Kinematic };\n    Box2D.Target;\n"
                                                       "    Box2D.CharacterController;\n    Box2D.Circle"));
    PURR_CHECK(has(text_of(&s, "Assets/Set.prefab"), "    Box2D.CharacterController { slopeLimit = 60, stickSpeed = 7.5, gravityScale = 2, "
                                                     "layerMask = -2147483647 };\n"));
    unity_sources_free(&s);
    // ...and with a class that says it needs the Target too, there is one of it
    kicker_facts(root, "\"Box2D.CharacterController\", \"Box2D.Target\"", "");
    PURR_CHECK(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(times(text_of(&s, "Assets/Plain.prefab"), "Box2D.Target") == 1);
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A simulated class whose C# asks whether its object has a PurrRigidbody2D: one with a collider alone is on a Static Body
// that isn't its own, which the bake says beside it (Box2D.ColliderOnly). And where any code asks another object (the
// facts' "asksBodies2D"), a PurrRigidbody2D that is Static says it's its object's own (Box2D.OwnBody), and each one does
// where code may make a body Static ("setsBodyType2D")
PURR_TEST(unity_own_physics2d_a_class_that_asks_for_its_rigidbody2d)
{
    char *root = scratch("asks");
    static const char one[] = "  - component: {fileID: 104}\n", two[] = "  - component: {fileID: 103}\n  - component: {fileID: 104}\n";
#define ASKED_BOX "--- !u!61 &104\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Density: 1\n" \
                  "  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n  m_EdgeRadius: 0\n"
#define ASKED_BODY(type) "--- !u!114 &103\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 100}\n  m_BodyType: " type "\n  m_Simulated: 1\n" \
                         "  m_AngularDamping: 0\n" ASKED_BOX
    kicker_prefab(root, "Kicked", "7e570000000000000000000000000001", two, ASKED_BODY("0"));
    kicker_prefab(root, "Still", "7e570000000000000000000000000002", two, ASKED_BODY("2"));
    kicker_prefab(root, "Wall", "7e570000000000000000000000000003", one, ASKED_BOX);
    static const char *const facts[][2] = {{"", ""},
                                           {"\"Box2D.ColliderOnly\"", ""},
                                           {"", ",\n  \"asksBodies2D\": true"},
                                           {"", ",\n  \"asksBodies2D\": true,\n  \"setsBodyType2D\": true"}};
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    for (int i = 0; i < 4; i++) {
        kicker_facts(root, facts[i][0], facts[i][1]);
        PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
        PURR_CHECK(lacks(said, "error"));
        PURR_CHECK(has(text_of(&s, "Assets/Wall.prefab"), i == 1 ? "    Box2D.Body { type = Box2D.BodyType.Static };\n    Box2D.ColliderOnly;\n    Box2D.Box"
                                                                 : "    Box2D.Body { type = Box2D.BodyType.Static };\n    Box2D.Box"));
        PURR_CHECK(has(text_of(&s, "Assets/Still.prefab"), i >= 2 ? "    Box2D.Body { type = Box2D.BodyType.Static };\n    Box2D.OwnBody;\n    Box2D.Box"
                                                                  : "    Box2D.Body { type = Box2D.BodyType.Static };\n    Box2D.Box"));
        PURR_CHECK(has(text_of(&s, "Assets/Kicked.prefab"), i == 3 ? "    Box2D.Body;\n    Box2D.OwnBody;\n    Box2D.Box" : "    Box2D.Body;\n    Box2D.Box"));
        unity_sources_free(&s);
    }
    free(assets);
    free(root);
}

// A prefab of one object with no class: a Rigidbody2D (its Use Auto Mass and Mass) and a box a meter across of
// density 2
static void classless_body(const char *root, const char *name, const char *guid, const char *auto_mass, const char *mass)
{
    char file[512], text[4096];
    snprintf(text, sizeof text,
             "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n"
             "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 103}\n"
             "  - component: {fileID: 104}\n  m_Name: %s\n  m_IsActive: 1\n"
             "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
             "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n"
             "  m_Father: {fileID: 0}\n"
             "--- !u!114 &103\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 100}\n  m_BodyType: 0\n  m_Simulated: 1\n"
             "  m_UseAutoMass: %s\n  m_Mass: %s\n"
             "--- !u!61 &104\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Density: 2\n"
             "  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n  m_EdgeRadius: 0\n",
             name, auto_mass, mass);
    snprintf(file, sizeof file, "Assets/%s.prefab", name);
    put(root, file, text);
    snprintf(file, sizeof file, "Assets/%s.prefab.meta", name);
    snprintf(text, sizeof text, "fileFormatVersion: 2\nguid: %s\n", guid);
    put(root, file, text);
}

static bool says(const char *said, const char *expected)
{
    if (strcmp(said, expected) == 0) return true;
    printf("    said:\n%s\n    not:\n%s\n", said, expected);
    return false;
}

// A simulated class whose C# reads or sets its object's Rigidbody2D's mass or inertia needs the Box2D.Weight Unity's
// numbers are kept in: the bake writes it after the body on each object of the
// class, with the Inspector's Mass (Unity's clamp: a Mass of 0 is 0.0001) and its shapes' inertia for each kilogram,
// as Box2D works it out, so the body's first tick reads Unity's numbers. With Use Auto Mass, its colliders' mass and
// `automatic`. One with no collider weighs its Mass, with no inertia for each kilogram, whatever its class does: Unity's
// falls by its Mass, and Box2D would give it none. Other objects with no such class have none; where any code of the game
// weighs a body it's handed (the facts' "weighsEveryBody2D"), every Rigidbody2D's object has one
PURR_TEST(unity_own_physics2d_a_class_that_weighs_its_rigidbody2d)
{
    char *root = scratch("weighs");
    kicker_facts(root, "\"Box2D.Body\", \"Box2D.Weight\"", "");
    static const char two[] = "  - component: {fileID: 103}\n  - component: {fileID: 104}\n";
    kicker_prefab(root, "Heavy", "7e570000000000000000000000000001", two, KICKER_BODY("1"));
    kicker_prefab(root, "Auto", "7e570000000000000000000000000002", two,
                  "--- !u!114 &103\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 100}\n  m_BodyType: 0\n  m_Simulated: 1\n"
                  "  m_UseAutoMass: 1\n  m_Mass: 5\n"
                  "--- !u!58 &104\nCircleCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Density: 2\n"
                  "  m_Offset: {x: 0, y: 0}\n  m_Radius: 1\n");
    kicker_prefab(root, "Hollow", "7e570000000000000000000000000003", "  - component: {fileID: 103}\n",
                  "--- !u!114 &103\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 100}\n  m_BodyType: 0\n  m_Simulated: 1\n"
                  "  m_UseAutoMass: 0\n  m_Mass: 0\n");
    classless_body(root, "Plain", "7e570000000000000000000000000004", "0", "3");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "error") && lacks(said, "no collider"));
    const char *heavy = text_of(&s, "Assets/Heavy.prefab");
    if (!has(heavy, "    Box2D.Weight { mass = 2, inertiaPerKilogram = 0.166666667 };\n    Box2D.Box"))
        printf("    the heavy one baked as:\n%s\n", heavy ? heavy : "(nothing)");
    PURR_CHECK(has(heavy, "    Box2D.Weight { mass = 2, inertiaPerKilogram = 0.166666667 };\n    Box2D.Box"));
    // (a circle of a meter's radius and density 2: 2π kilograms, and half its radius squared for each)
    const char *automatic = text_of(&s, "Assets/Auto.prefab");
    if (!has(automatic, "    Box2D.Weight { mass = 6.28318531, inertiaPerKilogram = 0.5, automatic = true };\n"))
        printf("    the automatic one baked as:\n%s\n", automatic ? automatic : "(nothing)");
    PURR_CHECK(has(automatic, "    Box2D.Weight { mass = 6.28318531, inertiaPerKilogram = 0.5, automatic = true };\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Hollow.prefab"), "    Box2D.Weight { mass = 0.0001 };\n"));
    PURR_CHECK(lacks(text_of(&s, "Assets/Plain.prefab"), "Box2D.Weight"));
    unity_sources_free(&s);
    // ...and where code weighs another's body: the classless one's too
    kicker_facts(root, "\"Box2D.Body\"", ",\n  \"weighs2D\": true,\n  \"weighsEveryBody2D\": true");
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "error"));
    PURR_CHECK(has(text_of(&s, "Assets/Plain.prefab"), "    Box2D.Weight { mass = 3, inertiaPerKilogram = 0.166666667 };\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Heavy.prefab"), "    Box2D.Weight { mass = 2, inertiaPerKilogram = 0.166666667 };\n"));
    unity_sources_free(&s);
    // ...and with no code that weighs a body: the one with no collider's alone
    kicker_facts(root, "\"Box2D.Body\"", "");
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(says(said, ""));
    PURR_CHECK(has(text_of(&s, "Assets/Hollow.prefab"), "    Box2D.Weight { mass = 0.0001 };\n"));
    PURR_CHECK(lacks(text_of(&s, "Assets/Heavy.prefab"), "Box2D.Weight"));
    PURR_CHECK(lacks(text_of(&s, "Assets/Auto.prefab"), "Box2D.Weight"));
    PURR_CHECK(lacks(text_of(&s, "Assets/Plain.prefab"), "Box2D.Weight"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// Physics 2D's settings with its Layer Collision Matrix `matrix` (32 rows of four bytes, each row's lowest first) and
// its queries' two settings
static void physics2d_settings_put(const char *root, const char *matrix, const int hit_triggers, const int start_inside)
{
    char text[1024];
    snprintf(text, sizeof text, "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n--- !u!19 &1\nPhysics2DSettings:\n"
                                "  m_ObjectHideFlags: 0\n  m_QueriesHitTriggers: %d\n  m_QueriesStartInColliders: %d\n"
                                "  m_LayerCollisionMatrix: %s\n", hit_triggers, start_inside, matrix);
    put(root, "ProjectSettings/Physics2DSettings.asset", text);
}

// An object `name` on `layer`, its Transform (children, father, position), and its components' documents after it
#define AN_OBJECT(id, name, layer, components, children, father, position) \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n" components \
    "  m_Layer: " layer "\n  m_Name: " name "\n  m_IsActive: 1\n" \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: " position "\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:" children "\n" \
    "  m_Father: {fileID: " father "}\n"
#define A_BOX(id, object) \
    "--- !u!61 &" #id "\nBoxCollider2D:\n  m_GameObject: {fileID: " #object "}\n  m_Enabled: 1\n  m_Density: 1\n" \
    "  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n  m_EdgeRadius: 0\n"

// Each 2D collider on its object's layer, as 3D's are: its filter the layer's
// bit and what the layer's row of Physics 2D's Layer Collision Matrix meets, with bit 32, the queries'. A body of a
// kilogram over four boxes on layer 8 (Haunt), a part of it on Default (Floor) and one on 31 with two boxes (Roof, its
// second box a part of its own on the same layer); the matrix has Default and 8 not meet. Where the code reads the
// matrix (Physics2D.GetIgnoreLayerCollision: the facts' "layerMatrix2D"), the build declares it. Then with Unity's
// default matrix: a collider on Default has no filter, Box2D's own being Default's, which meets every layer
PURR_TEST(unity_own_physics2d_layers)
{
    char *root = scratch("layers");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.85f2\n");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"layerMatrix2D\": true }\n");
    const layer_matrix matrix = matrix_without_0_and_8();
    physics2d_settings_put(root, matrix.digits, 1, 1);
    put(root, "Assets/Haunt.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        AN_OBJECT(1, "Haunt", "8", "  - component: {fileID: 102}\n  - component: {fileID: 103}\n",
                  "\n  - {fileID: 201}\n  - {fileID: 301}", "0", "{x: 0, y: 0, z: 0}")
        "--- !u!114 &102\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 100}\n  m_BodyType: 0\n  m_Simulated: 1\n"
        "  m_UseAutoMass: 0\n  m_Mass: 1\n"
        A_BOX(103, 100)
        AN_OBJECT(2, "Floor", "0", "  - component: {fileID: 203}\n", " []", "101", "{x: 2, y: 0, z: 0}")
        A_BOX(203, 200)
        AN_OBJECT(3, "Roof", "31", "  - component: {fileID: 303}\n  - component: {fileID: 304}\n", " []", "101",
                  "{x: 0, y: 2, z: 0}")
        A_BOX(303, 300)
        A_BOX(304, 300));
    put(root, "Assets/Haunt.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000001\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(says(said, ""));
    const char *haunt = text_of(&s, "Assets/Haunt.prefab");
    PURR_CHECK(has(haunt, "    Box2D.Box { density = 0.25, friction = 0.4 };\n"
                          "    Box2D.CollisionFilter { category = 256, mask = 0x1FFFFFFFE };\n"));
    PURR_CHECK(has(haunt, "        Box2D.Part;\n        Box2D.Box { offset = float2(2, 0), density = 0.25, friction = 0.4 };\n"
                          "        Box2D.CollisionFilter { category = 1, mask = 0x1FFFFFEFF };\n"));
    PURR_CHECK(has(haunt, "        Box2D.Part;\n        Box2D.Box { offset = float2(0, 2), density = 0.25, friction = 0.4 };\n"
                          "        Box2D.CollisionFilter { category = 2147483648, mask = 0x1FFFFFFFF };\n"
                          "        entity BoxCollider2D_2 // Roof's second BoxCollider2D\n"));
    PURR_CHECK(has(haunt, "            Box2D.Part;\n"
                          "            Box2D.Box { offset = float2(0, 2), density = 0.25, friction = 0.4 };\n"
                          "            Box2D.CollisionFilter { category = 2147483648, mask = 0x1FFFFFFFF };\n        }\n"));
    PURR_CHECK(has(text_of(&s, UNITY_SOURCE_PATH),
                   "namespace UnityEngine.LayerMatrix2D\n{\n    const int[32] COLLIDES = [0xFFFFFEFF, 0xFFFFFFFF, 0xFFFFFFFF, "
                   "0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFE, 0xFFFFFFFF"));
    unity_sources_free(&s);
    // Unity's default matrix: Floor, on Default, has none; the others keep theirs, every layer met
    physics2d_settings_put(root, matrix_default().digits, 1, 1);
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    haunt = text_of(&s, "Assets/Haunt.prefab");
    PURR_CHECK(has(haunt, "    Box2D.CollisionFilter { category = 256, mask = 0x1FFFFFFFF };\n"));
    PURR_CHECK(has(haunt, "        Box2D.Box { offset = float2(2, 0), density = 0.25, friction = 0.4 };\n    }\n"));
    PURR_CHECK(has(text_of(&s, UNITY_SOURCE_PATH), "    const int[32] COLLIDES = [0xFFFFFFFF, 0xFFFFFFFF, "));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// Physics 2D's matrix as each editor writes it, which is 3D's form (unity_own_physics_layer_matrix_as_each_editor_writes_it):
// 6000.6's `u` after the digits changes nothing. A line that is no matrix is said once, of 2D's own file and page, however
// many colliders ask for it, and every layer then meets every other; an empty one is Unity's default, and nothing to say.
// So is a whole file that can't be read
PURR_TEST(unity_own_physics2d_layer_matrix_as_each_editor_writes_it)
{
    char *root = scratch("matrix");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.6.6f1\n");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"layerMatrix2D\": true }\n");
    put(root, "Assets/Haunt.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        AN_OBJECT(1, "Haunt", "8", "  - component: {fileID: 102}\n  - component: {fileID: 103}\n  - component: {fileID: 104}\n",
                  "\n  - {fileID: 201}", "0", "{x: 0, y: 0, z: 0}")
        "--- !u!114 &102\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 100}\n  m_BodyType: 0\n  m_Simulated: 1\n"
        "  m_UseAutoMass: 0\n  m_Mass: 1\n"
        A_BOX(103, 100)
        A_BOX(104, 100)
        AN_OBJECT(2, "Floor", "0", "  - component: {fileID: 203}\n", " []", "101", "{x: 2, y: 0, z: 0}")
        A_BOX(203, 200));
    put(root, "Assets/Haunt.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000001\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[4096];
    const layer_matrix matrix = matrix_without_0_and_8_and_31();
    char written[300];
    static const struct { const char *before; int digits; const char *after; bool read, unreadable; } lines[] = {
        {"", MATRIX_DIGITS, "", true, false}, {"", MATRIX_DIGITS, "u", true, false},
        {"{_typeName: unsigned int, _data: ", MATRIX_DIGITS, "}", true, false}, {"", MATRIX_DIGITS, "q", false, true},
        {"", MATRIX_DIGITS - MATRIX_ROW, "u", false, true}, {"", 0, "", false, false},
    };
    for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++) {
        snprintf(written, sizeof written, "%s%.*s%s", lines[i].before, lines[i].digits, matrix.digits, lines[i].after);
        physics2d_settings_put(root, written, 1, 1);
        PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
        PURR_CHECK(says(said, lines[i].unreadable ? matrix_unread("Physics2DSettings.asset", "Physics 2D", written) : ""));
        const char *haunt = text_of(&s, "Assets/Haunt.prefab"), *all = text_of(&s, UNITY_SOURCE_PATH);
        if (lines[i].read) {
            PURR_CHECK(has(haunt, "Box2D.CollisionFilter { category = 256, mask = 0x1FFFFFFFE };\n"));
            PURR_CHECK(has(haunt, "Box2D.CollisionFilter { category = 1, mask = 0x17FFFFEFF };\n"));
            PURR_CHECK(has(all, "    const int[32] COLLIDES = [0x7FFFFEFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, "
                                "0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFE, 0xFFFFFFFF"));
            PURR_CHECK(has(all, "0xFFFFFFFF, 0xFFFFFFFE];\n"));
        } else {
            // (A collider on Default whose row meets every layer has no filter: physics2d_filter)
            PURR_CHECK(has(haunt, "Box2D.CollisionFilter { category = 256, mask = 0x1FFFFFFFF };\n"));
            PURR_CHECK(lacks(haunt, "category = 1,"));
            PURR_CHECK(has(all, "    const int[32] COLLIDES = [0xFFFFFFFF, 0xFFFFFFFF, "));
        }
        unity_sources_free(&s);
    }
    // A whole file the bake can't read, or only as far as a merge's conflict markers: said, and the same default
    for (int i = 0; i < SETTINGS_UNREAD; i++) {
        put(root, "ProjectSettings/Physics2DSettings.asset", settings_unread[i].text);
        PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
        char expected[1024];
        PURR_CHECK(says(said, settings_unread_said(expected, sizeof expected, &settings_unread[i], "Physics2DSettings.asset",
                                                   "settings, where every layer collides with every other")));
        PURR_CHECK(has(text_of(&s, "Assets/Haunt.prefab"), "Box2D.CollisionFilter { category = 256, mask = 0x1FFFFFFFF };\n"));
        unity_sources_free(&s);
    }
    free(assets);
    free(root);
}

// The project's settings of the simulation's 2D queries: they meet triggers and a collider they start in, as Unity's
// do with Queries Hit Triggers and Queries Start In Colliders on, their defaults. Either turned off is said where the
// simulated code asks Unity's 2D queries (its lowered C# has them), and nowhere else
PURR_TEST(unity_own_physics2d_query_settings)
{
    char *root = scratch("queries");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.85f2\n");
    put(root, "Assets/Game.purr", "scene Main { }\n");
    physics2d_settings_put(root, matrix_default().digits, 0, 0);
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(says(said, ""));
    unity_sources_free(&s);
    put(root, UNITY_CSHARP_FOLDER "Game.purr", "Box2D.QueryFilter UnityQueryFilter2D(int layers)\n{\n"
                                               "    return Box2D.QueryFilter { category = -1, mask = long(layers) };\n}\n");
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(says(said, "ProjectSettings/Physics2DSettings.asset: warning: Queries Hit Triggers is off, but "
                          "simulated 2D queries still hit triggers. Put triggers on a layer those queries mask out, "
                          "or turn the setting on (Project Settings > Physics "
                          "2D)\nProjectSettings/Physics2DSettings.asset: warning: Queries Start In Colliders is off, "
                          "but simulated 2D rays and casts still hit a collider they start in. Mask out that "
                          "collider's layer, or turn the setting on (Project Settings > Physics 2D)\n"));
    unity_sources_free(&s);
    physics2d_settings_put(root, matrix_default().digits, 1, 1);
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(says(said, ""));
    unity_sources_free(&s);
    // What the match does its own way, said where it's changed: a mask by its bits
    put(root, "ProjectSettings/Physics2DSettings.asset",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!19 &1\nPhysics2DSettings:\n  m_ObjectHideFlags: 0\n  m_VelocityIterations: 8\n"
        "  m_PositionIterations: 6\n  m_BaumgarteScale: 0.2\n  m_CallbacksOnDisable: 0\n"
        "  m_SimulationLayers:\n    serializedVersion: 2\n    m_Bits: 4294967294\n");
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(says(said, "ProjectSettings/Physics2DSettings.asset: warning: Project Settings > Physics 2D has Position Iterations and Simulation "
                          "Layers changed, which do nothing in the match. Reset them\n"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// Linear Sleep Tolerance is every dynamic body's, where the project changed it and the body may sleep
PURR_TEST(unity_own_physics2d_sleep_tolerance)
{
    static const struct { const char *tolerance, *body, *settings; } cases[] = {
        {"0.01", "", NULL},
        {"0.02", "", NULL}, // (the package's own is above it already)
        {"0.5", "", "sleepSpeed = 0.5"},
        {"0.001", "", "sleepSpeed = 0.001"},
        {"0", "", "sleepSpeed = 0"},
        {"0.5", "  m_SleepingMode: 0\n", "sleepSpeed = 0 "},
        {"0.5", "  m_BodyType: 1\n", NULL},
    };
    char *root = scratch("sleeps"), *assets = path_join(root, "Assets");
    static char said[4096];
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.85f2\n");
    put(root, "Assets/Game.purr", "scene Main { }\n");
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        char file[1024];
        snprintf(file, sizeof file, "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n--- !u!19 &1\nPhysics2DSettings:\n  m_ObjectHideFlags: 0\n"
                                    "  m_LinearSleepTolerance: %s\n", cases[i].tolerance);
        put(root, "ProjectSettings/Physics2DSettings.asset", file);
        snprintf(file, sizeof file, "--- !u!114 &103\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
                                    "  m_Script: {fileID: 11500000, guid: " PURR_RIGIDBODY_2D_GUID ", type: 3}\n  m_Mass: 1\n%s"
                                    "--- !u!61 &104\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Size: {x: 1, y: 1}\n",
                 cases[i].body);
        unitys_prefab(root, "Crate", "5ee9000000000000000000000000f002", "  - component: {fileID: 103}\n  - component: {fileID: 104}\n", file);
        unity_sources s;
        PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
        const char *crate = text_of(&s, "Assets/Crate.prefab");
        PURR_CHECK(has(crate, "Box2D.Body") && says(said, ""));
        PURR_CHECK(cases[i].settings ? has(crate, cases[i].settings) : lacks(crate, "sleepSpeed"));
        unity_sources_free(&s);
    }
    free(assets);
    free(root);
}

// Max Rotation Speed as it's written, never less than Unity takes, and a number where it's none; Unity's 360 where nothing says it
PURR_TEST(unity_own_physics2d_max_speeds)
{
    static const char *const turns[][2] = {{"", "360"}, {"  m_MaxRotationSpeed: 45\n", "45"}, {"  m_MaxRotationSpeed: 0\n", "0.0001"},
                                           {"  m_MaxRotationSpeed: -5\n", "0.0001"}, {"  m_MaxRotationSpeed: Infinity\n", "1e+09"}};
    char *root = scratch("turns"), *assets = path_join(root, "Assets");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.85f2\n");
    put(root, "Assets/Game.purr", "scene Main { }\n");
    for (size_t i = 0; i < sizeof turns / sizeof turns[0]; i++) {
        char file[256], line[96];
        snprintf(file, sizeof file, "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n--- !u!19 &1\nPhysics2DSettings:\n  m_ObjectHideFlags: 0\n%s", turns[i][0]);
        snprintf(line, sizeof line, "        physics.engineTurnLimit = %s;\n", turns[i][1]);
        put(root, "ProjectSettings/Physics2DSettings.asset", file);
        unity_sources s;
        static char said[8192];
        PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
        PURR_CHECK(has(text_of(&s, UNITY_PROJECT_PATH), line) && says(said, ""));
        unity_sources_free(&s);
    }
    // ...and Max Translation Speed, where it isn't Unity's 100 meters a step, which is past Box2D's own limit
    static const char *const speeds[][2] = {{"100", NULL}, {"2", "2"}, {"0", "0.0001"}, {"Infinity", "1e+09"}};
    for (size_t i = 0; i < sizeof speeds / sizeof speeds[0]; i++) {
        char file[256], line[96];
        snprintf(file, sizeof file, "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n--- !u!19 &1\nPhysics2DSettings:\n  m_ObjectHideFlags: 0\n"
                                    "  m_MaxTranslationSpeed: %s\n", speeds[i][0]);
        if (speeds[i][1]) snprintf(line, sizeof line, "        physics.engineSpeedLimit = %s;\n", speeds[i][1]);
        put(root, "ProjectSettings/Physics2DSettings.asset", file);
        unity_sources s;
        static char said[8192];
        PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
        const char *project = text_of(&s, UNITY_PROJECT_PATH);
        PURR_CHECK((speeds[i][1] ? has(project, line) : lacks(project, "engineSpeedLimit")) && says(said, ""));
        unity_sources_free(&s);
    }
    free(assets);
    free(root);
}

// A PolygonCollider2D of `paths` (Unity's YAML of m_Paths' items) on object `object`
#define A_POLYGON(id, object, paths) \
    "--- !u!60 &" #id "\nPolygonCollider2D:\n  m_GameObject: {fileID: " #object "}\n  m_Enabled: 1\n  m_Density: 1\n" \
    "  m_Offset: {x: 0, y: 0}\n  m_Points:\n    m_Paths:\n" paths
// An EdgeCollider2D of `points` (Unity's YAML of m_Points' items), and `more`
#define AN_EDGE(id, object, points, more) \
    "--- !u!68 &" #id "\nEdgeCollider2D:\n  m_GameObject: {fileID: " #object "}\n  m_Enabled: 1\n  m_Density: 1\n" \
    "  m_EdgeRadius: 0\n  m_Offset: {x: 0, y: 0}\n  m_Points:\n" points more

// Shapes Unity draws that the simulation can't hold all of, each said at its object with what to do: a polygon whose
// path crosses itself (a bow), one no wider than a centimeter (a sliver), an edge whose Use Adjacent Start Point is on,
// and a box whose material isn't in the project.
// And what it holds as Unity does, said nothing of: a hole with an island in it (a moat: the island a piece of its own),
// an edge with a point twice (one segment), a box of a material Unity 2022 saved (no combine modes: Unity's defaults),
// and a body whose only colliders are edges, which weigh nothing (a kite: it weighs its Mass by itself)
PURR_TEST(unity_own_physics2d_shapes_said)
{
    char *root = scratch("shapes");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.85f2\n");
    put(root, "Assets/Old.physicsMaterial2D", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!62 &6200000\n"
                                              "PhysicsMaterial2D:\n  m_Name: Old\n  friction: 0.25\n  bounciness: 0.5\n");
    put(root, "Assets/Old.physicsMaterial2D.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000009\n");
    static const char first[] =
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        AN_OBJECT(1, "Bow", "0", "  - component: {fileID: 102}\n", " []", "0", "{x: 0, y: 0, z: 0}")
        A_POLYGON(102, 100, "    - - {x: 0, y: 0}\n      - {x: 2, y: 2}\n      - {x: 2, y: 0}\n      - {x: 0, y: 2}\n")
        AN_OBJECT(2, "Sliver", "0", "  - component: {fileID: 202}\n", " []", "0", "{x: 4, y: 0, z: 0}")
        A_POLYGON(202, 200, "    - - {x: 0, y: 0}\n      - {x: 5, y: 0}\n      - {x: 5, y: 0.001}\n")
        AN_OBJECT(3, "Kite", "0", "  - component: {fileID: 302}\n  - component: {fileID: 303}\n", " []", "0",
                  "{x: 12, y: 0, z: 0}")
        "--- !u!114 &302\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 300}\n  m_BodyType: 0\n  m_Simulated: 1\n"
        "  m_UseAutoMass: 0\n  m_Mass: 1\n"
        AN_EDGE(303, 300, "  - {x: 0, y: 0}\n  - {x: 1, y: 1}\n", "")
        AN_OBJECT(4, "Rail", "0", "  - component: {fileID: 402}\n", " []", "0", "{x: 16, y: 0, z: 0}")
        AN_EDGE(402, 400, "  - {x: 0, y: 0}\n  - {x: 0, y: 0}\n  - {x: 1, y: 0}\n", "  m_UseAdjacentStartPoint: 1\n");
    static const char second[] =
        AN_OBJECT(5, "Lost", "0", "  - component: {fileID: 502}\n", " []", "0", "{x: 20, y: 0, z: 0}")
        A_BOX(502, 500)
        "  m_Material: {fileID: 6200000, guid: 7e5700000000000000000000000000ff, type: 2}\n"
        AN_OBJECT(6, "Moat", "0", "  - component: {fileID: 602}\n", " []", "0", "{x: 30, y: 0, z: 0}")
        A_POLYGON(602, 600, "    - - {x: 0, y: 0}\n      - {x: 6, y: 0}\n      - {x: 6, y: 6}\n      - {x: 0, y: 6}\n"
                            "    - - {x: 1, y: 1}\n      - {x: 5, y: 1}\n      - {x: 5, y: 5}\n      - {x: 1, y: 5}\n"
                            "    - - {x: 2, y: 2}\n      - {x: 4, y: 2}\n      - {x: 4, y: 4}\n      - {x: 2, y: 4}\n")
        AN_OBJECT(7, "Aged", "0", "  - component: {fileID: 702}\n", " []", "0", "{x: 40, y: 0, z: 0}")
        A_BOX(702, 700)
        "  m_Material: {fileID: 6200000, guid: 7e570000000000000000000000000009, type: 2}\n";
    static char scene[sizeof first + sizeof second];
    snprintf(scene, sizeof scene, "%s%s", first, second);
    put(root, "Assets/Odd.unity", scene);
    put(root, "Assets/Odd.unity.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000001\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Odd.unity: warning: Bow (\"Bow\") has a PolygonCollider2D whose path crosses itself "
                         "or another, so parts of it may be left out. Fix its paths so none of them cross\n"));
    PURR_CHECK(has(said, "Assets/Odd.unity: warning: Sliver (\"Sliver\") has a PolygonCollider2D that fills nothing, "
                         "or is under a centimeter wide, so it's left out of the simulation. Give it a path of at "
                         "least three points with some area\n"));
    PURR_CHECK(lacks(said, "Kite"));
    PURR_CHECK(has(said, "Assets/Odd.unity: warning: Rail (\"Rail\") has an EdgeCollider2D with Use Adjacent Start "
                         "Point or End Point, which aren't supported, so bodies can catch on its ends. Turn them off, "
                         "or add UnityOnlyPhysics to keep Unity's physics\n"));
    PURR_CHECK(has(said, "Assets/Odd.unity: warning: Lost (\"Lost\") has a BoxCollider2D whose Physics Material 2D "
                         "isn't in the project, so it uses its PurrRigidbody2D's material, or Unity's default (0.4 "
                         "friction, no bounce). Set it to a material in the project\n"));
    PURR_CHECK(lacks(said, "Moat"));
    PURR_CHECK(lacks(said, "Aged"));
    PURR_CHECK(lacks(said, "error"));
    const char *odd = text_of(&s, "Assets/Odd.unity");
    // The sliver: a static body of no shape
    PURR_CHECK(has(odd, "    entity Sliver // Sliver\n    {\n        UnityEngine.Source { asset = 0, node = 2 };\n"
                        "        Box2D.Body { type = Box2D.BodyType.Static, position = float2(4, 0) };\n    }\n"));
    // The kite: its Mass, which its edge has none of
    PURR_CHECK(has(strstr(odd, "    entity Kite // Kite\n"), "        Box2D.Weight { mass = 1 };\n"
                                                            "        Box2D.Segment { a = float2(0, 0), b = float2(1, 1), friction = 0.4 };\n"));
    // The rail: one segment, the point twice none
    PURR_CHECK(has(odd, "        Box2D.Body { type = Box2D.BodyType.Static, position = float2(16, 0) };\n"
                        "        Box2D.Segment { a = float2(0, 0), b = float2(1, 0), friction = 0.4 };\n    }\n"));
    // The moat: the ring round the hole in pieces, and the island in it a piece of its own
    PURR_CHECK(has(odd, "Box2D.Polygon { points = [float2(2, 4), float2(2, 2), float2(4, 2), float2(4, 4)], friction = 0.4 };\n"));
    // A material of Unity 2022's: its friction and bounciness, mixed as Unity's defaults mix
    PURR_CHECK(has(odd, "        Box2D.Box { friction = 0.25, bounce = 0.5 };\n"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// The layer settings Unity's 2D physics has on each collider and body, which do nothing in the match: each said to be set back to
// what Unity has it at
PURR_TEST(unity_own_physics2d_settings_that_do_nothing)
{
    char *root = scratch("settings");
#define BITS(key, bits) "  m_" key ":\n    serializedVersion: 2\n    m_Bits: " bits "\n"
    put(root, "Assets/Yard.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        AN_OBJECT(1, "Deaf", "0", "  - component: {fileID: 102}\n", " []", "0", "{x: 0, y: 0, z: 0}")
        A_BOX(102, 100) BITS("ForceSendLayers", "4294967294") BITS("ContactCaptureLayers", "0") BITS("ForceReceiveLayers", "4294967295")
        AN_OBJECT(2, "Mixed", "0", "  - component: {fileID: 202}\n", " []", "0", "{x: 4, y: 0, z: 0}")
        A_BOX(202, 200) BITS("ExcludeLayers", "32") BITS("CallbackLayers", "0")
        AN_OBJECT(3, "Body", "0", "  - component: {fileID: 302}\n  - component: {fileID: 303}\n", " []", "0", "{x: 12, y: 0, z: 0}")
        "--- !u!114 &302\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 300}\n  m_BodyType: 0\n  m_Simulated: 1\n"
        "  m_UseAutoMass: 0\n  m_Mass: 1\n" BITS("IncludeLayers", "8")
        A_BOX(303, 300) BITS("CallbackLayers", "4294967295"));
#undef BITS
    put(root, "Assets/Yard.unity.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000001\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(has(said, "warning: Deaf (\"Deaf\") has a BoxCollider2D with Force Send Layers and Contact Capture Layers set, which do nothing in "
                         "the match. Set them to Everything\n"));
    PURR_CHECK(has(said, "warning: Mixed (\"Mixed\") has a BoxCollider2D with Exclude Layers and Callback Layers set, which do nothing in the "
                         "match. Set Exclude Layers to Nothing, and Callback Layers to Everything\n"));
    PURR_CHECK(has(said, "warning: Body (\"Body\") has a PurrRigidbody2D with Include Layers set, which does nothing in the match. Set it to Nothing\n"));
    PURR_CHECK(times(said, " set, which") == 3);
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A circle on the object, and `more`
#define A_CIRCLE(id, object, more) \
    "--- !u!58 &" #id "\nCircleCollider2D:\n  m_GameObject: {fileID: " #object "}\n  m_Enabled: 1\n  m_Density: 1\n" \
    "  m_Offset: {x: 0, y: 0}\n  m_Radius: 0.5\n" more

// A simulated class whose C# turns its object's collider on and off (`GetComponent<Collider2D>().enabled`: the facts'
// "Box2D.CollisionFilter") has the switch in the object's filter, which the bake writes where it would leave it out
// (a collider on Default, Unity's default matrix), and turned off where the collider is off in the scene, which is then
// baked so that the code can turn it on. Each other collider of the object is a part of its own, whatever its kind,
// with a filter of its own; so is each further segment of an edge, which the code turns with the first. An object with
// no collider needs none.
PURR_TEST(unity_own_physics2d_a_class_that_turns_its_collider)
{
    char *root = scratch("switched");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Kicker\", \"class\": \"Game.Kicker\", "
        "\"file\": \"Assets/Scripts/Kicker.cs\", \"line\": 4, \"fields\": [], \"requires\": [\"Box2D.CollisionFilter\"], "
        "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []}\n");
    put(root, "Assets/Scripts/Kicker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    kicker_prefab(root, "Lone", "7e570000000000000000000000000001", "  - component: {fileID: 103}\n", A_BOX(103, 100));
    kicker_prefab(root, "Hidden", "7e570000000000000000000000000002", "  - component: {fileID: 103}\n",
                  "--- !u!61 &103\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 0\n  m_Density: 1\n"
                  "  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n  m_EdgeRadius: 0\n");
    kicker_prefab(root, "Twins", "7e570000000000000000000000000003",
                  "  - component: {fileID: 103}\n  - component: {fileID: 104}\n", A_BOX(103, 100) A_BOX(104, 100));
    kicker_prefab(root, "Bare", "7e570000000000000000000000000004", "", "");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(says(said, ""));
    PURR_CHECK(has(text_of(&s, "Assets/Lone.prefab"),
                   "    Box2D.Box { friction = 0.4 };\n    Box2D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Hidden.prefab"),
                   "    Box2D.Box { friction = 0.4 };\n"
                   "    Box2D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF, off = true };\n"));
    // The second box a part, its filter its own: not turned with the first
    const char *twins = text_of(&s, "Assets/Twins.prefab");
    PURR_CHECK(has(twins, "    Box2D.Box { friction = 0.4 };\n    Box2D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n"));
    PURR_CHECK(has(twins, "        Box2D.Part;\n        Box2D.Box { friction = 0.4 };\n"
                          "        Box2D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n    }\n"));
    PURR_CHECK(lacks(text_of(&s, "Assets/Bare.prefab"), "CollisionFilter"));
    unity_sources_free(&s);
    // ...and a circle beside a box, and an edge of two segments
    kicker_prefab(root, "Pair", "7e570000000000000000000000000005",
                  "  - component: {fileID: 103}\n  - component: {fileID: 104}\n", A_BOX(103, 100) A_CIRCLE(104, 100, ""));
    kicker_prefab(root, "Fence", "7e570000000000000000000000000006", "  - component: {fileID: 103}\n",
                  AN_EDGE(103, 100, "  - {x: 0, y: 0}\n  - {x: 1, y: 0}\n  - {x: 2, y: 1}\n", ""));
    PURR_CHECK(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(says(said, ""));
    const char *both = text_of(&s, "Assets/Pair.prefab");
    PURR_CHECK(has(both, "    Box2D.Box { friction = 0.4 };\n    Box2D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n"));
    PURR_CHECK(has(both, "        Box2D.Part;\n        Box2D.Circle { friction = 0.4 };\n"
                         "        Box2D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n    }\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Fence.prefab"),
                   "        Box2D.Part;\n        Box2D.PieceOf { collider = this.root };\n"
                   "        Box2D.Segment { a = float2(1, 0), b = float2(2, 1), friction = 0.4 };\n"
                   "        Box2D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n    }\n"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A collider cut into pieces is one collider to the simulation's queries (Box2D.PieceOf): each piece but the first names
// the entity that has the first. That entity has no other collider's shape, so a polygon's first piece is its object's
// where nothing comes before it (a rail, whose edge is then a part), and a part's beside a box (a bin, whose box and
// circle are its own), which its own second piece names
PURR_TEST(unity_own_physics2d_the_pieces_of_a_collider)
{
    char *root = scratch("pieces");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Kicker\", \"class\": \"Game.Kicker\", "
        "\"file\": \"Assets/Scripts/Kicker.cs\", \"line\": 4, \"fields\": [], \"requires\": [], "
        "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []}\n");
    put(root, "Assets/Scripts/Kicker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
#define AN_ELL "    - - {x: 0, y: 0}\n      - {x: 3, y: 0}\n      - {x: 3, y: 1}\n      - {x: 1, y: 1}\n      - {x: 1, y: 3}\n      - {x: 0, y: 3}\n"
    kicker_prefab(root, "Rail", "7e570000000000000000000000000001", "  - component: {fileID: 103}\n  - component: {fileID: 104}\n",
                  A_POLYGON(103, 100, AN_ELL) AN_EDGE(104, 100, "  - {x: 0, y: 0}\n  - {x: 1, y: 0}\n", ""));
    kicker_prefab(root, "Bin", "7e570000000000000000000000000002",
                  "  - component: {fileID: 103}\n  - component: {fileID: 104}\n  - component: {fileID: 105}\n",
                  A_POLYGON(103, 100, AN_ELL) A_BOX(104, 100) A_CIRCLE(105, 100, ""));
#undef AN_ELL
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(says(said, ""));
    const char *rail = text_of(&s, "Assets/Rail.prefab");
    PURR_CHECK(has(rail, "    Box2D.Body { type = Box2D.BodyType.Static };\n    Box2D.Polygon {"));
    PURR_CHECK(has(rail, "        Box2D.Part;\n        Box2D.PieceOf { collider = this.root };\n        Box2D.Polygon {"));
    PURR_CHECK(has(rail, "        Box2D.Part;\n        Box2D.Segment {"));
    const char *bin = text_of(&s, "Assets/Bin.prefab");
    PURR_CHECK(has(bin, "    Box2D.Body { type = Box2D.BodyType.Static };\n    Box2D.Box { friction = 0.4 };\n    Box2D.Circle { friction = 0.4 };\n"));
    PURR_CHECK(has(bin, "        Box2D.Part;\n        Box2D.Polygon {"));
    PURR_CHECK(has(bin, "        Box2D.Part;\n        Box2D.PieceOf { collider = PolygonCollider2D_1 };\n        Box2D.Polygon {"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A simulated class whose C# sets its object's Collider2D's offset or material (the facts' "UnityCollider2DShape",
// Lowerer.Unity.Physics2D.Materials.cs) has the collider's Offset and its object's axes on its body after its shape, in
// the object's UnityCollider2DShape, through which the code moves it: left out where they're Unity's defaults, the axes
// scaled by the object's scale. Its field of a PhysicsMaterial2D (the form "material2d") holds the friction and
// bounciness of the asset it names, and its combine modes where they aren't Unity's defaults, and is none where it names
// none or one not in the project (said). A circle beside the box is a part with its own
// UnityCollider2DShape. An object with no collider needs none. A scene's
// instance of the prefab that sets the field to another material, or to none, has that one's numbers.
PURR_TEST(unity_own_physics2d_a_class_that_shapes_its_collider)
{
    char *root = scratch("shaped");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Kicker\", \"class\": \"Game.Kicker\", "
        "\"file\": \"Assets/Scripts/Kicker.cs\", \"line\": 4, \"fields\": ["
        "{\"name\": \"ice\", \"key\": \"ice\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0}, "
        "{\"name\": \"none\", \"key\": \"none\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0, "
        "\"default\": \"UnityPhysicsMaterial2D { friction = 0 }\"}, "
        "{\"name\": \"gone\", \"key\": \"gone\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0}], "
        "\"requires\": [\"UnityCollider2DShape\"], \"methods\": [], \"commands\": []}], "
        "\"shapes\": [{\"form\": \"material2d\", \"type\": \"UnityPhysicsMaterial2D\"}], \"enums\": []}\n");
    put(root, "Assets/Scripts/Kicker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    put(root, "Assets/Ice.physicsMaterial2D", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!62 &6200000\n"
                                              "PhysicsMaterial2D:\n  m_Name: Ice\n  friction: 0\n  bounciness: 0.5\n"
                                              "  m_FrictionCombine: 2\n  m_BounceCombine: 4\n");
    put(root, "Assets/Ice.physicsMaterial2D.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000009\n");
    static const char fields[] = "  ice: {fileID: 6200000, guid: 7e570000000000000000000000000009, type: 2}\n"
                                 "  none: {fileID: 0}\n"
                                 "  gone: {fileID: 6200000, guid: 7e5700000000000000000000000000ff, type: 2}\n";
    char more[2048];
    snprintf(more, sizeof more, "%s" A_BOX(103, 100), fields);
    kicker_prefab(root, "Lone", "7e570000000000000000000000000001", "  - component: {fileID: 103}\n", more);
    snprintf(more, sizeof more, "%s"
             "--- !u!61 &103\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Density: 1\n"
             "  m_Offset: {x: 0.25, y: -0.5}\n  m_Size: {x: 1, y: 1}\n  m_EdgeRadius: 0\n", fields);
    kicker_prefab(root, "Moved", "7e570000000000000000000000000002", "  - component: {fileID: 103}\n", more);
    kicker_prefab(root, "Bare", "7e570000000000000000000000000003", "", fields);
    snprintf(more, sizeof more, "%s" A_BOX(103, 100) "--- !u!114 &104\n" PURR_RIGIDBODY_2D_YAML
             "  m_GameObject: {fileID: 100}\n  m_BodyType: 1\n  m_Simulated: 1\n"
             "  m_Material: {fileID: 6200000, guid: 7e570000000000000000000000000009, type: 2}\n", fields);
    kicker_prefab(root, "Slab", "7e570000000000000000000000000006", "  - component: {fileID: 103}\n  - component: {fileID: 104}\n", more);
    snprintf(more, sizeof more, "%s"
             "--- !u!61 &103\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Density: 1\n"
             "  m_Material: {fileID: 6200000, guid: 7e570000000000000000000000000009, type: 2}\n"
             "  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n  m_EdgeRadius: 0\n", fields);
    kicker_prefab(root, "Icy", "7e570000000000000000000000000007", "  - component: {fileID: 103}\n", more);
    // An object scaled by 2 along x: its x twice as long on its body
    put(root, "Assets/Wide.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n"
        "  - component: {fileID: 103}\n  m_Name: Wide\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n"
        "  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 0, y: 0, z: 0}\n"
        "  m_LocalScale: {x: 2, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
        "--- !u!114 &102\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
        "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000cafe, type: 3}\n"
        "--- !u!114 &103\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 100}\n  m_BodyType: 0\n  m_Simulated: 1\n"
        "  m_UseAutoMass: 0\n  m_Mass: 1\n"
        "--- !u!58 &104\nCircleCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Density: 1\n"
        "  m_Offset: {x: 1, y: 0}\n  m_Radius: 0.5\n");
    put(root, "Assets/Wide.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000004\n");
    // A scene's Lone that sets ice to another material, none to Ice and gone to nothing
    put(root, "Assets/Rubber.physicsMaterial2D", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!62 &6200000\n"
                                                 "PhysicsMaterial2D:\n  m_Name: Rubber\n  friction: 1\n  bounciness: 0.25\n");
    put(root, "Assets/Rubber.physicsMaterial2D.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000000a\n");
    put(root, "Assets/Rink.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
        "    - target: {fileID: 102, guid: 7e570000000000000000000000000001, type: 3}\n      propertyPath: ice\n"
        "      value:\n      objectReference: {fileID: 6200000, guid: 7e57000000000000000000000000000a, type: 2}\n"
        "    - target: {fileID: 102, guid: 7e570000000000000000000000000001, type: 3}\n      propertyPath: none\n"
        "      value:\n      objectReference: {fileID: 6200000, guid: 7e570000000000000000000000000009, type: 2}\n"
        "    - target: {fileID: 102, guid: 7e570000000000000000000000000001, type: 3}\n      propertyPath: gone\n"
        "      value:\n      objectReference: {fileID: 0}\n"
        "    m_RemovedComponents: []\n"
        "  m_SourcePrefab: {fileID: 100100000, guid: 7e570000000000000000000000000001, type: 3}\n"
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 500}\n");
    put(root, "Assets/Rink.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00d\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    const char *lone = text_of(&s, "Assets/Lone.prefab");
    PURR_CHECK(has(lone, "    Box2D.Box { friction = 0.4 };\n    UnityCollider2DShape;\n"));
    PURR_CHECK(has(lone, "ice = UnityPhysicsMaterial2D { friction = 0, bounciness = 0.5, frictionCombine = 2, which = 0x3388d9b8f0e3f537 }"));
    PURR_CHECK(has(lone, "none = UnityPhysicsMaterial2D { friction = 0.4, bounciness = 0 }"));
    PURR_CHECK(has(lone, "gone = UnityPhysicsMaterial2D { friction = 0.4, bounciness = 0 }"));
    PURR_CHECK(has(text_of(&s, "Assets/Moved.prefab"),
                   "    Box2D.Box { offset = float2(0.25, -0.5), friction = 0.4 };\n"
                   "    UnityCollider2DShape { offset = float2(0.25, -0.5) };\n"));
    PURR_CHECK(lacks(text_of(&s, "Assets/Bare.prefab"), "UnityCollider2DShape"));
    PURR_CHECK(has(text_of(&s, "Assets/Wide.prefab"),
                   "UnityCollider2DShape { offset = float2(1, 0), x = float2(2, 0) };\n"));
    PURR_CHECK(lacks(said, "Kicker.ice"));
    PURR_CHECK(has(said, " has Kicker.gone, whose Physics Material 2D isn't in the project, so it's null, "
                         "and a collider given it uses its Rigidbody2D's. Set the field to a Physics Material 2D in Assets\n"));
    // A box of no material on a Rigidbody2D that has one: that one's numbers are its own now, and what code gives it back
    // with null; one that has a material says which, by the number a field of the same asset has
    PURR_CHECK(has(text_of(&s, "Assets/Slab.prefab"), "    Box2D.Box { friction = 0, bounce = 0.5 };\n"
                                                      "    Box2D.Mixing { friction = Box2D.Mix.Multiply };\n"
                                                      "    UnityCollider2DShape { friction = 0, bounce = 0.5, frictionCombine = 2, combines = 34 };\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Icy.prefab"), "    Box2D.Box { friction = 0, bounce = 0.5 };\n"
                                                     "    Box2D.Mixing { friction = Box2D.Mix.Multiply };\n"
                                                     "    UnityCollider2DShape { combines = 34, material = 0x3388d9b8f0e3f537 };\n"));
    PURR_CHECK(lacks(said, "(\"\") has Kicker.none"));
    PURR_CHECK(has(text_of(&s, "Assets/Rink.unity"),
                   "Kicker { ice = UnityPhysicsMaterial2D { friction = 1, bounciness = 0.25, which = 0x2210427670a9e305 }, "
                   "none = UnityPhysicsMaterial2D { friction = 0, bounciness = 0.5, frictionCombine = 2, which = 0x3388d9b8f0e3f537 }, "
                   "gone = UnityPhysicsMaterial2D { friction = 0.4, bounciness = 0 } };\n"));
    PURR_CHECK(lacks(said, "Rink.unity: warning: Lone (\"Lone\") has Kicker.none"));
    PURR_CHECK(lacks(said, "Rink.unity: warning: Lone (\"Lone\") has Kicker.gone"));
    PURR_CHECK(lacks(said, "error"));
    unity_sources_free(&s);
    // ...and a circle beside the box: a part, its shape its own
    snprintf(more, sizeof more, "%s" A_BOX(103, 100) A_CIRCLE(104, 100, ""), fields);
    kicker_prefab(root, "Pair", "7e570000000000000000000000000005",
                  "  - component: {fileID: 103}\n  - component: {fileID: 104}\n", more);
    PURR_CHECK(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "error"));
    PURR_CHECK(has(text_of(&s, "Assets/Pair.prefab"), "    Box2D.Box { friction = 0.4 };\n    UnityCollider2DShape;\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Pair.prefab"),
                   "        Box2D.Part;\n        Box2D.Circle { friction = 0.4 };\n        UnityCollider2DShape;\n    }\n"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// An entity's Mixing is all its shapes', so of one object's colliders those whose materials combine otherwise than the first
// solid one's are each a part of their own, with its own: a circle of Slick, which combines both by Average, on a body whose
// own material, Grip, combines friction by Maximum and is the box's, which names none.
PURR_TEST(unity_own_physics2d_colliders_that_combine_otherwise)
{
    char *root = scratch("combine");
    put(root, "Assets/Slick.physicsMaterial2D", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!62 &6200000\n"
                                                "PhysicsMaterial2D:\n  m_Name: Slick\n  friction: 0.1\n  bounciness: 0\n"
                                                "  m_FrictionCombine: 0\n  m_BounceCombine: 0\n");
    put(root, "Assets/Slick.physicsMaterial2D.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000008\n");
    put(root, "Assets/Grip.physicsMaterial2D", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!62 &6200000\n"
                                               "PhysicsMaterial2D:\n  m_Name: Grip\n  friction: 1\n  bounciness: 0\n"
                                               "  m_FrictionCombine: 4\n  m_BounceCombine: 4\n");
    put(root, "Assets/Grip.physicsMaterial2D.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000009\n");
    put(root, "Assets/Crate.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n"
        "  - component: {fileID: 103}\n  - component: {fileID: 104}\n  m_Name: Crate\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
        "--- !u!114 &102\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 100}\n  m_BodyType: 1\n  m_Simulated: 1\n"
        "  m_Material: {fileID: 6200000, guid: 7e570000000000000000000000000009, type: 2}\n"
        A_BOX(103, 100) A_CIRCLE(104, 100, "  m_Material: {fileID: 6200000, guid: 7e570000000000000000000000000008, type: 2}\n"));
    put(root, "Assets/Crate.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000001\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[4096];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    const char *crate = text_of(&s, "Assets/Crate.prefab");
    PURR_CHECK(has(crate, "    Box2D.Box { density = 0.560099154, friction = 1 };\n    Box2D.Mixing { friction = Box2D.Mix.Maximum };\n"));
    PURR_CHECK(has(crate, "    entity CircleCollider2D_1 // Crate's first CircleCollider2D\n"));
    PURR_CHECK(has(crate, "        Box2D.Circle { density = 0.560099154, friction = 0.1 };\n"
                          "        Box2D.Mixing { friction = Box2D.Mix.Average, bounce = Box2D.Mix.Average };\n"));
    PURR_CHECK(lacks(said, "warning") && lacks(said, "error"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A collider that names no material, nor its Rigidbody2D, has the project's Default Material, its friction and how it
// combines; one with its own has that
PURR_TEST(unity_own_physics2d_the_projects_default_material)
{
    char *root = scratch("default");
    put(root, "ProjectSettings/Physics2DSettings.asset",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!19 &1\nPhysics2DSettings:\n  m_Gravity: {x: 0, y: -9.81}\n"
        "  m_DefaultMaterial: {fileID: 6200000, guid: 7e570000000000000000000000000008, type: 2}\n");
    put(root, "Assets/Slick.physicsMaterial2D", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!62 &6200000\n"
                                                "PhysicsMaterial2D:\n  m_Name: Slick\n  friction: 0.1\n  bounciness: 0.5\n"
                                                "  m_FrictionCombine: 3\n  m_BounceCombine: 4\n");
    put(root, "Assets/Slick.physicsMaterial2D.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000008\n");
    put(root, "Assets/Grip.physicsMaterial2D", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!62 &6200000\n"
                                               "PhysicsMaterial2D:\n  m_Name: Grip\n  friction: 1\n  bounciness: 0\n");
    put(root, "Assets/Grip.physicsMaterial2D.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000009\n");
    put(root, "Assets/Crate.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n"
        "  - component: {fileID: 103}\n  - component: {fileID: 104}\n  m_Name: Crate\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
        "--- !u!114 &102\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 100}\n  m_BodyType: 1\n  m_Simulated: 1\n"
        A_BOX(103, 100) A_CIRCLE(104, 100, "  m_Material: {fileID: 6200000, guid: 7e570000000000000000000000000009, type: 2}\n"));
    put(root, "Assets/Crate.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000001\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[4096];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    const char *crate = text_of(&s, "Assets/Crate.prefab");
    PURR_CHECK(has(crate, "friction = 0.1, bounce = 0.5 };\n    Box2D.Mixing { friction = Box2D.Mix.Minimum };\n"));
    PURR_CHECK(has(crate, "friction = 1 };\n"));
    PURR_CHECK(times(crate, "Box2D.Mixing") == 1);
    PURR_CHECK(lacks(said, "warning") && lacks(said, "error"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A platform's box (Used By Effector or not) and its PlatformEffector2D, as Unity adds one but for its Rotational Offset
// and whether it's on
#define A_LEDGE(id, used)                                                                                              \
    "--- !u!61 &" #id "\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Density: 1\n"              \
    "  m_UsedByEffector: " used "\n  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 4, y: 0.5}\n  m_EdgeRadius: 0\n"
#define AN_EFFECTOR(id, on, offset)                                                                                    \
    "--- !u!251 &" #id "\nPlatformEffector2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: " on "\n"                   \
    "  m_RotationalOffset: " offset "\n  m_UseOneWay: 1\n  m_SurfaceArc: 180\n  m_UseSideFriction: 0\n"                \
    "  m_UseSideBounce: 0\n  m_SideArc: 1\n"

// A simulated class whose C# turns its object's PlatformEffector2D (`rotationalOffset`: the facts'
// "UnityPlatformEffector2D", Lowerer.Unity.Physics2D.Platform.cs) has the effector's Rotational Offset in Unity's
// degrees after the entity's OneWay, and its object's turn on its body in radians (a child turned a quarter on its
// Rigidbody2D's object), each left out where it's 0. An object whose effector is missing, or with no
// collider Used By Effector, is said with what to do; one that is off is baked off, solid from every side, for the code to
// turn on. Two boxes Used By Effector are one platform: the second is a part
// with a OneWay of its own, which the code turns too.
PURR_TEST(unity_own_physics2d_a_class_that_turns_its_platform)
{
    char *root = scratch("platform");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Ledge\", \"class\": \"Game.Ledge\", "
        "\"file\": \"Assets/Scripts/Ledge.cs\", \"line\": 4, \"fields\": [], \"requires\": [\"UnityPlatformEffector2D\"], "
        "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []}\n");
    put(root, "Assets/Scripts/Ledge.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    static const char two[] = "  - component: {fileID: 103}\n  - component: {fileID: 104}\n";
    kicker_prefab(root, "Level", "7e570000000000000000000000000001", two, A_LEDGE(103, "1") AN_EFFECTOR(104, "1", "0"));
    kicker_prefab(root, "Tilted", "7e570000000000000000000000000002", two, A_LEDGE(103, "1") AN_EFFECTOR(104, "1", "90"));
    // A child turned a quarter on its parent's Rigidbody2D, with the class, the box and the effector
    put(root, "Assets/Turned.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &200\nGameObject:\n  m_Component:\n  - component: {fileID: 201}\n  - component: {fileID: 202}\n"
        "  m_Name: Carrier\n  m_IsActive: 1\n"
        "--- !u!4 &201\nTransform:\n  m_GameObject: {fileID: 200}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:\n  - {fileID: 101}\n"
        "  m_Father: {fileID: 0}\n"
        "--- !u!114 &202\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 200}\n  m_BodyType: 1\n  m_Simulated: 1\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n"
        "  - component: {fileID: 103}\n  - component: {fileID: 104}\n  m_Name: Turned\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n"
        "  m_LocalRotation: {x: 0, y: 0, z: 0.70710678, w: 0.70710678}\n  m_LocalPosition: {x: 0, y: 1, z: 0}\n"
        "  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 201}\n"
        "--- !u!114 &102\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
        "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000cafe, type: 3}\n"
        A_LEDGE(103, "1") AN_EFFECTOR(104, "1", "0"));
    put(root, "Assets/Turned.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000003\n");
    kicker_prefab(root, "Off", "7e570000000000000000000000000004", two, A_LEDGE(103, "1") AN_EFFECTOR(104, "0", "0"));
    kicker_prefab(root, "Bare", "7e570000000000000000000000000005", "  - component: {fileID: 103}\n", A_LEDGE(103, "1"));
    kicker_prefab(root, "Unused", "7e570000000000000000000000000006", two, A_LEDGE(103, "0") AN_EFFECTOR(104, "1", "0"));
    kicker_prefab(root, "Twice", "7e570000000000000000000000000007",
                  "  - component: {fileID: 103}\n  - component: {fileID: 104}\n  - component: {fileID: 105}\n",
                  A_LEDGE(103, "1") AN_EFFECTOR(104, "1", "0") A_LEDGE(105, "1"));
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_CHECK(!bake_saying(assets, box2d, 1, &s, said, sizeof said));
    static const char turns[] = " has Ledge, whose code sets its PlatformEffector2D, but the object ";
    char expected[1024];
    snprintf(expected, sizeof expected, "%shas no PlatformEffector2D. Add one\n", turns);
    PURR_CHECK(lacks(said, "Off.prefab"));
    PURR_CHECK(has(said, "Assets/Bare.prefab: error: "));
    PURR_CHECK(has(said, expected));
    snprintf(expected, sizeof expected, "%shas no collider with Used By Effector. Turn it on for its collider\n", turns);
    PURR_CHECK(has(said, "Assets/Unused.prefab: error: "));
    PURR_CHECK(has(said, expected));
    PURR_CHECK(lacks(said, "Twice.prefab"));
    PURR_CHECK(lacks(said, "Level.prefab"));
    PURR_CHECK(lacks(said, "Tilted.prefab"));
    PURR_CHECK(lacks(said, "Turned.prefab"));
    unity_sources_free(&s);
    // ...and without them: the others bake with what the code turns
    static const char *const faulty[] = {"Assets/Bare.prefab", "Assets/Unused.prefab"};
    for (size_t i = 0; i < sizeof faulty / sizeof faulty[0]; i++) {
        char *path = path_join(root, faulty[i]);
        sys_remove_tree(path);
        free(path);
    }
    PURR_CHECK(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(said, "error"));
    PURR_CHECK(times(text_of(&s, "Assets/Twice.prefab"), "Box2D.OneWay { sideArc") == 2);
    PURR_CHECK(times(text_of(&s, "Assets/Twice.prefab"), "UnityPlatformEffector2D;") == 1);
    const char *level = text_of(&s, "Assets/Level.prefab");
    const char *tilted = text_of(&s, "Assets/Tilted.prefab");
    const char *turned = text_of(&s, "Assets/Turned.prefab");
    if (!has(turned, "UnityPlatformEffector2D { turn = 1.57079633 };\n"))
        printf("    the platforms baked as:\n%s\n%s\n%s\n", level ? level : "(nothing)", tilted ? tilted : "(nothing)",
               turned ? turned : "(nothing)");
    PURR_CHECK(has(level, "    Box2D.OneWay { sideArc = 0.0174532925, sideFriction = false, sideBounce = false };\n"
                          "    UnityPlatformEffector2D;\n"));
    PURR_CHECK(has(tilted, "    Box2D.OneWay { angle = 1.57079633, sideArc = 0.0174532925, sideFriction = false, "
                           "sideBounce = false };\n    UnityPlatformEffector2D { rotationalOffset = 90 };\n"));
    PURR_CHECK(has(turned, "Box2D.OneWay { angle = 1.57079633, sideArc = 0.0174532925, sideFriction = false, "
                           "sideBounce = false };\n"));
    PURR_CHECK(has(turned, "UnityPlatformEffector2D { turn = 1.57079633 };\n"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A body whose code may switch one of its colliders keeps the mass Unity's has while they come and go: a Box2D.Weight of
// it, and each collider the density it weighs by when it's on and solid, one that is off in the Inspector too. A body of one
// collider needs none, whose mass is the body's whatever it is; nor does one that doesn't move; Use Auto Mass does with one
PURR_TEST(unity_own_physics2d_a_switched_bodys_weight)
{
    char *root = scratch("weighs");
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Kicker\", \"class\": \"Game.Kicker\", "
        "\"file\": \"Assets/Scripts/Kicker.cs\", \"line\": 4, \"fields\": [], \"requires\": [\"Box2D.CollisionFilter\"], "
        "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []}\n");
    put(root, "Assets/Scripts/Kicker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
#define A_BODY(type, automatic)                                                                                        \
    "--- !u!114 &110\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 100}\n  m_BodyType: " type "\n  m_Simulated: 1\n" \
    "  m_Mass: 3\n  m_UseAutoMass: " automatic "\n"
#define A_SQUARE(id, on)                                                                                               \
    "--- !u!61 &" id "\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: " on "\n  m_Density: 1\n"            \
    "  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n  m_EdgeRadius: 0\n"
    static const char one[] = "  - component: {fileID: 110}\n  - component: {fileID: 103}\n";
    static const char two[] = "  - component: {fileID: 110}\n  - component: {fileID: 103}\n  - component: {fileID: 104}\n";
    kicker_prefab(root, "Pair", "7e570000000000000000000000000001", two, A_BODY("0", "0") A_SQUARE("103", "1") A_SQUARE("104", "0"));
    kicker_prefab(root, "Lone", "7e570000000000000000000000000002", one, A_BODY("0", "0") A_SQUARE("103", "1"));
    kicker_prefab(root, "Lift", "7e570000000000000000000000000003", two, A_BODY("1", "0") A_SQUARE("103", "1") A_SQUARE("104", "1"));
    kicker_prefab(root, "Auto", "7e570000000000000000000000000004", one, A_BODY("0", "1") A_SQUARE("103", "1"));
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_CHECK(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    const char *pair = text_of(&s, "Assets/Pair.prefab");
    PURR_CHECK(has(pair, "    Box2D.Weight { mass = 3, inertiaPerKilogram = 0.166666667 };\n"
                         "    Box2D.Box { density = 3, friction = 0.4 };\n"));
    PURR_CHECK(has(pair, "        Box2D.Box { density = 3, friction = 0.4 };\n"
                         "        Box2D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF, off = true };\n"));
    PURR_CHECK(lacks(text_of(&s, "Assets/Lone.prefab"), "Box2D.Weight") && lacks(text_of(&s, "Assets/Lift.prefab"), "Box2D.Weight"));
    PURR_CHECK(has(text_of(&s, "Assets/Auto.prefab"), "    Box2D.Weight { mass = 1, inertiaPerKilogram = 0.166666667, automatic = true };\n"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// What a game's code does to any object's Collider2D or PlatformEffector2D (the facts' "...EveryCollider2D" and
// "turnsEveryPlatform2D"), every object is baked for, of a class that does none of it too: the switch in each
// collider's filter, one that is off there, off; each one's UnityCollider2DShape, with a Mixing where code gives
// materials; every effector's
// UnityPlatformEffector2D, one that is off too; the marks of a part and of Unity's kinds. In a game whose code does
// none, nothing of it. Parts are in the Inspector's order, whatever their kinds
PURR_TEST(unity_own_physics2d_what_code_does_to_any_objects)
{
    char *root = scratch("anyones");
    put(root, "Assets/Scripts/Kicker.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    static const char two[] = "  - component: {fileID: 103}\n  - component: {fileID: 104}\n";
    kicker_prefab(root, "Pair", "7e570000000000000000000000000001", two,
                  A_CIRCLE(103, 100, "") "--- !u!61 &104\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 0\n"
                  "  m_Density: 1\n  m_Offset: {x: 1, y: 0}\n  m_Size: {x: 1, y: 1}\n  m_EdgeRadius: 0\n");
    kicker_prefab(root, "Ledge", "7e570000000000000000000000000002", two, A_LEDGE(103, "1") AN_EFFECTOR(104, "0", "90"));
    static const struct {
        const char *facts, *pair, *ledge;
    } cases[] = {
        {"", NULL, NULL},
        {", \"switchesEveryCollider2D\": true, \"namesColliderParts\": true",
         "    Box2D.Circle { friction = 0.4 };\n    Box2D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF };\n", NULL},
        {", \"shapesEveryCollider2D\": true", "    Box2D.Circle { friction = 0.4 };\n    UnityCollider2DShape;\n", NULL},
        {", \"shapesEveryCollider2D\": true, \"givesMaterials2D\": true",
         "    Box2D.Circle { friction = 0.4 };\n    Box2D.Mixing;\n    UnityCollider2DShape;\n", NULL},
        {", \"givesMaterials2D\": true", "    Box2D.Circle { friction = 0.4 };\n", NULL}, // (To its own alone, which the Kicker doesn't)
        {", \"turnsEveryPlatform2D\": true", NULL,
         "    Box2D.CollisionFilter { category = 0x100000001, mask = 0x1FFFFFFFF };\n"
         "    Box2D.OneWay { angle = 1.57079633, arc = 6.28318531 };\n"
         "    UnityPlatformEffector2D { rotationalOffset = 90, enabled = false };\n"},
        {", \"namesCollider2DKinds\": true", "UnityCollider2DKind { kind = 2 };\n", NULL},
    };
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        char json[1024];
        snprintf(json, sizeof json, "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Kicker\", \"class\": \"Game.Kicker\", "
                                    "\"file\": \"Assets/Scripts/Kicker.cs\", \"line\": 4, \"fields\": [], \"requires\": [], "
                                    "\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []%s}\n", cases[i].facts);
        char *path = path_join(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX);
        sys_remove_tree(path);
        free(path);
        put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, json);
        PURR_CHECK(bake_saying(assets, box2d, 1, &s, said, sizeof said));
        const char *pair = text_of(&s, "Assets/Pair.prefab"), *ledge = text_of(&s, "Assets/Ledge.prefab");
        if (cases[i].pair) PURR_CHECK(has(pair, cases[i].pair));
        if (cases[i].ledge) PURR_CHECK(has(ledge, cases[i].ledge));
        PURR_CHECK(cases[i].ledge || lacks(ledge, "UnityPlatformEffector2D"));
        if (i == 1) {
            PURR_CHECK(has(pair, "        Box2D.Part;\n"));
            PURR_CHECK(has(pair, "        UnityColliderPart { collider = 1 };\n"));
            PURR_CHECK(has(pair, "        Box2D.CollisionFilter { category = 1, mask = 0x1FFFFFFFF, off = true };\n"));
        } else {
            PURR_CHECK(lacks(pair, "Box2D.Box") && lacks(pair, "Collision") && lacks(pair, "UnityColliderPart"));
        }
        if (i == 0) PURR_CHECK(lacks(pair, "UnityCollider2D"));
        PURR_CHECK(strstr(cases[i].pair ? cases[i].pair : "", "Mixing") || lacks(pair, "Mixing"));
        unity_sources_free(&s);
    }
    free(assets);
    free(root);
}

// A Unity 2D object of its own whose `components` are listed, at `x`, with `children` (Unity's YAML of m_Children)
// under `father` (0 for a root)
#define A_LEVEL(id, name, components, children, father, x) \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n" components \
    "  m_Layer: 0\n  m_Name: " name "\n  m_IsActive: 1\n" \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: {x: " x ", y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:" children "\n" \
    "  m_Father: {fileID: " father "}\n"
// A TilemapCollider2D, a CompositeCollider2D of a Geometry Type (0 Outlines, 1 Polygons) and a Rigidbody2D of Unity's
// of a Body Type (0 Dynamic, 2 Static), each as Unity 6000.3 saves it but for what the bake doesn't read
#define A_TILEMAP(id, object, operation) \
    "--- !u!19719996 &" #id "\nTilemapCollider2D:\n  m_GameObject: {fileID: " #object "}\n  m_Enabled: 1\n" \
    "  m_Density: 1\n  m_Material: {fileID: 0}\n  m_IsTrigger: 0\n  m_CompositeOperation: " operation "\n" \
    "  m_Offset: {x: 0, y: 0}\n  m_MaximumTileChangeCount: 1000\n"
#define A_COMPOSITE(id, object, geometry) \
    "--- !u!66 &" #id "\nCompositeCollider2D:\n  m_GameObject: {fileID: " #object "}\n  m_Enabled: 1\n" \
    "  m_Density: 1\n  m_Material: {fileID: 0}\n  m_IsTrigger: 0\n  m_CompositeOperation: 0\n" \
    "  m_Offset: {x: 0, y: 0}\n  m_GeometryType: " geometry "\n  m_GenerationType: 0\n  m_EdgeRadius: 0\n"
#define A_UNITY_BODY_2D(id, object, type) \
    "--- !u!50 &" #id "\nRigidbody2D:\n  m_GameObject: {fileID: " #object "}\n  m_BodyType: " type "\n  m_Simulated: 1\n"

// A scene's TilemapCollider2D and CompositeCollider2D are the shapes the editor exported of each (Library/Purr/meshes/
// <scene's guid>_<collider's fileID>.shapes2d, as PurrShapes2D writes them, here by hand): a tilemap alone is a static
// body of its tiles' polygons, the first the object's and each after it a part; a composite of Polygons on the Static
// Rigidbody2D Unity requires of it is the match's static scenery, not Unity's own, with its polygons, and the tilemap and
// the child's box it merges have no shape of their own and nothing is said of them; a composite of Outlines is the
// segments of its chain. A tilemap the editor hasn't exported is left out and said, in a scene or a prefab, with each the
// bake read listed for the editor to export; a composite on a Dynamic Rigidbody2D, with no PurrRigidbody2D, stays Unity's.
PURR_TEST(unity_own_physics2d_tilemaps_and_composites)
{
    char *root = scratch("tilemaps");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.3.27f1\n");
    static const char first[] =
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_LEVEL(1, "Tiles", "  - component: {fileID: 102}\n", " []", "0", "2")
        A_TILEMAP(102, 100, "0")
        A_LEVEL(2, "Merged", "  - component: {fileID: 202}\n  - component: {fileID: 203}\n  - component: {fileID: 204}\n",
                "\n  - {fileID: 301}", "0", "40")
        A_UNITY_BODY_2D(202, 200, "2")
        A_TILEMAP(203, 200, "1")
        A_COMPOSITE(204, 200, "1")
        A_LEVEL(3, "Block", "  - component: {fileID: 302}\n", " []", "201", "3")
        A_BOX(302, 300) "  m_CompositeOperation: 1\n";
    static const char second[] =
        A_LEVEL(4, "Outlined", "  - component: {fileID: 402}\n  - component: {fileID: 403}\n", " []", "0", "80")
        A_UNITY_BODY_2D(402, 400, "2")
        A_COMPOSITE(403, 400, "0")
        A_LEVEL(5, "Unexported", "  - component: {fileID: 502}\n", " []", "0", "120")
        A_TILEMAP(502, 500, "0")
        A_LEVEL(6, "Moving", "  - component: {fileID: 602}\n  - component: {fileID: 603}\n", " []", "0", "160")
        A_UNITY_BODY_2D(602, 600, "0")
        A_COMPOSITE(603, 600, "1");
    static char level[sizeof first + sizeof second];
    snprintf(level, sizeof level, "%s%s", first, second);
    put(root, "Assets/Level.unity", level);
    put(root, "Assets/Level.unity.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000a01\n");
    put(root, "Assets/Ledge.prefab", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
                                     A_LEVEL(1, "Ledge", "  - component: {fileID: 102}\n", " []", "0", "0") A_TILEMAP(102, 100, "0"));
    put(root, "Assets/Ledge.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000a02\n");
    // The tiles: two squares a meter wide, below the object's origin, as Unity's GetShapes gives them in its space
    put(root, "Library/Purr/meshes/7e570000000000000000000000000a01_102.shapes2d",
        "PURRSHAPES2D 1\np 0 4 1 -1 1 0 0 0 0 -1\np 0 4 2 -1 2 0 1 0 1 -1\n");
    // The composite of a floor with a step, in two convex pieces, as Unity's Clipper left them
    put(root, "Library/Purr/meshes/7e570000000000000000000000000a01_204.shapes2d",
        "PURRSHAPES2D 1\np 0 4 6 -1 6 1 4 1 4 0\np 0 4 6 -1 4 0 -6 0 -6 -1\n");
    // ...and its outline, a closed chain of edges
    put(root, "Library/Purr/meshes/7e570000000000000000000000000a01_403.shapes2d",
        "PURRSHAPES2D 1\ne 0 5 -1 -1 1 -1 1 0 -1 0 -1 -1\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    const char *baked = text_of(&s, "Assets/Level.unity");
    PURR_REQUIRE(baked != NULL);
    // The tilemap alone: its first tile the object's, the second a part of its body
    PURR_CHECK(has(baked, "        Box2D.Polygon { points = [float2(1, -1), float2(1, 0), float2(0, 0), float2(0, -1)], friction = 0.4 };\n"));
    PURR_CHECK(has(baked, "TilemapCollider2D_1_2"));
    PURR_CHECK(has(baked, "Box2D.Polygon { points = [float2(2, -1), float2(2, 0), float2(1, 0), float2(1, -1)], friction = 0.4 };\n"));
    // The composite on its Static Rigidbody2D: the match's static scenery, its two pieces
    PURR_CHECK(has(baked, "    entity Merged // Merged\n"));
    PURR_CHECK(has(baked, "Box2D.Polygon { points = [float2(6, -1), float2(6, 1), float2(4, 1), float2(4, 0)], friction = 0.4 };\n"));
    PURR_CHECK(has(baked, "CompositeCollider2D_1_2"));
    PURR_CHECK(has(baked, "Box2D.Polygon { points = [float2(6, -1), float2(4, 0), float2(-6, 0), float2(-6, -1)], friction = 0.4 };\n"));
    PURR_CHECK(lacks(baked, "TilemapCollider2D_2"));
    PURR_CHECK(lacks(baked, "entity Block"));
    PURR_CHECK(lacks(baked, "Box2D.Box"));
    // The outline: four segments
    PURR_CHECK(has(baked, "Box2D.Segment { a = float2(-1, -1), b = float2(1, -1), friction = 0.4 };\n"));
    PURR_CHECK(has(baked, "Box2D.Segment { a = float2(1, 0), b = float2(-1, 0), friction = 0.4 };\n"));
    PURR_CHECK(has(baked, "CompositeCollider2D_1_4"));
    PURR_CHECK(lacks(baked, "CompositeCollider2D_1_5"));
    // Unity's own: the composite on a Dynamic Rigidbody2D, which moves it
    PURR_CHECK(lacks(baked, "entity Moving"));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Unexported (\"Unexported\") has a TilemapCollider2D whose "
                         "shapes the editor hasn't exported yet, so it's left out of this build. The editor will "
                         "export them and rebuild. If you use purr alone, build in the editor first\n"));
    PURR_CHECK(has(said, "Assets/Ledge.prefab: warning: Ledge (\"\") has a TilemapCollider2D whose shapes the editor "
                         "hasn't exported yet, so it's left out of this build. The editor will export them and rebuild. "
                         "If you use purr alone, build in the editor first\n"));
    PURR_CHECK(lacks(said, "Merged"));
    PURR_CHECK(lacks(said, "Block"));
    PURR_CHECK(lacks(said, "Outlined"));
    PURR_CHECK(lacks(said, "Tiles"));
    PURR_CHECK(lacks(said, "error"));
    // What the editor is to export: each of the scene's and the prefab's the bake read
    PURR_CHECK(has(s.meshes, "7e570000000000000000000000000a01 102 shapes2d\n"));
    PURR_CHECK(has(s.meshes, "7e570000000000000000000000000a01 204 shapes2d\n"));
    PURR_CHECK(has(s.meshes, "7e570000000000000000000000000a01 403 shapes2d\n"));
    PURR_CHECK(has(s.meshes, "7e570000000000000000000000000a01 502 shapes2d\n"));
    PURR_CHECK(has(s.meshes, "7e570000000000000000000000000a02 102 shapes2d\n"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A CompositeCollider2D on a body that moves: its object has a PurrRigidbody2D, and the Rigidbody2D Unity requires of the
// composite, which can't be removed, says nothing whatever its Body Type. A Dynamic one's Mass is spread over its composite's
// polygons, two boxes of 1 and 2 square meters here; a Kinematic one is a platform; and one of Outlines, whose segments weigh
// nothing, weighs its Mass by itself. The colliders a composite merges, its object's own and a child's, have no shape of
// their own, nothing is said of any of it, and the editor is asked for each composite's shapes.
PURR_TEST(unity_own_physics2d_composites_on_moving_bodies)
{
    char *root = scratch("moving_composites");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.3.27f1\n");
#define A_MOVING(id, object, type, mass) \
    "--- !u!114 &" #id "\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: " #object "}\n  m_BodyType: " type "\n  m_Simulated: 1\n" \
    "  m_UseAutoMass: 0\n  m_Mass: " mass "\n"
#define FOUR(a, b, c, d) \
    "  - component: {fileID: " #a "}\n  - component: {fileID: " #b "}\n  - component: {fileID: " #c "}\n  - component: {fileID: " #d "}\n"
    static const char first[] =
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_LEVEL(1, "Ship", FOUR(102, 103, 104, 105), "\n  - {fileID: 201}", "0", "0")
        A_UNITY_BODY_2D(102, 100, "0")
        A_MOVING(103, 100, "0", "6")
        A_BOX(104, 100) "  m_CompositeOperation: 1\n"
        A_COMPOSITE(105, 100, "1")
        A_LEVEL(2, "Wing", "  - component: {fileID: 202}\n", " []", "101", "3")
        A_BOX(202, 200) "  m_CompositeOperation: 1\n";
    static const char second[] =
        A_LEVEL(3, "Lift", FOUR(302, 303, 304, 305), " []", "0", "40")
        A_UNITY_BODY_2D(302, 300, "1")
        A_MOVING(303, 300, "1", "1")
        A_TILEMAP(304, 300, "1")
        A_COMPOSITE(305, 300, "1")
        A_LEVEL(4, "Ring", FOUR(402, 403, 404, 405), " []", "0", "80")
        A_UNITY_BODY_2D(402, 400, "0")
        A_MOVING(403, 400, "0", "5")
        A_BOX(404, 400) "  m_CompositeOperation: 1\n"
        A_COMPOSITE(405, 400, "0");
    static char level[sizeof first + sizeof second];
    snprintf(level, sizeof level, "%s%s", first, second);
    put(root, "Assets/Fleet.unity", level);
    put(root, "Assets/Fleet.unity.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000c01\n");
    put(root, "Library/Purr/meshes/7e570000000000000000000000000c01_105.shapes2d",
        "PURRSHAPES2D 1\np 0 4 1 0 1 1 0 1 0 0\np 0 4 3 0 3 1 1 1 1 0\n");
    put(root, "Library/Purr/meshes/7e570000000000000000000000000c01_305.shapes2d",
        "PURRSHAPES2D 1\np 0 4 1 0 1 1 0 1 0 0\n");
    put(root, "Library/Purr/meshes/7e570000000000000000000000000c01_405.shapes2d",
        "PURRSHAPES2D 1\ne 0 5 -1 -1 1 -1 1 0 -1 0 -1 -1\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(says(said, ""));
    const char *baked = text_of(&s, "Assets/Fleet.unity");
    PURR_REQUIRE(baked != NULL);
    const char *ship = strstr(baked, "    entity Ship // Ship\n"), *lift = strstr(baked, "    entity Lift // Lift\n");
    const char *ring = strstr(baked, "    entity Ring // Ring\n");
    PURR_REQUIRE(ship && lift && ring);
    // 6 kilograms over 3 square meters: a density of 2 for each piece
    PURR_CHECK(has(ship, "        Box2D.Body { angularDamping = 0.05 };\n"
                         "        Box2D.Polygon { points = [float2(1, 0), float2(1, 1), float2(0, 1), float2(0, 0)], density = 2, friction = 0.4 };\n"));
    PURR_CHECK(has(ship, "            Box2D.Polygon { points = [float2(3, 0), float2(3, 1), float2(1, 1), float2(1, 0)], density = 2, friction = 0.4 };\n"));
    PURR_CHECK(lacks(baked, "Box2D.Box"));
    PURR_CHECK(lacks(baked, "entity Wing"));
    PURR_CHECK(has(lift, "        Box2D.Body { type = Box2D.BodyType.Kinematic, angularDamping = 0.05 };\n"
                         "        Box2D.Polygon { points = [float2(1, 0), float2(1, 1), float2(0, 1), float2(0, 0)], "));
    PURR_CHECK(has(ring, "        Box2D.Body { angularDamping = 0.05 };\n        Box2D.Weight { mass = 5 };\n"
                         "        Box2D.Segment { a = float2(-1, -1), b = float2(1, -1), friction = 0.4 };\n"));
    PURR_CHECK(has(s.meshes, "7e570000000000000000000000000c01 105 shapes2d\n"));
    PURR_CHECK(has(s.meshes, "7e570000000000000000000000000c01 305 shapes2d\n"));
    PURR_CHECK(has(s.meshes, "7e570000000000000000000000000c01 405 shapes2d\n"));
    PURR_CHECK(lacks(s.meshes, "7e570000000000000000000000000c01 304 shapes2d\n"));
    unity_sources_free(&s);
    free(assets);
    free(root);
#undef FOUR
#undef A_MOVING
}

// ...a CompositeCollider2D turned off (m_Enabled 0), as Unity saves one
#define A_COMPOSITE_OFF(id, object, geometry) \
    "--- !u!66 &" #id "\nCompositeCollider2D:\n  m_GameObject: {fileID: " #object "}\n  m_Enabled: 0\n" \
    "  m_Density: 1\n  m_Material: {fileID: 0}\n  m_IsTrigger: 0\n  m_CompositeOperation: 0\n" \
    "  m_Offset: {x: 0, y: 0}\n  m_GeometryType: " geometry "\n  m_GenerationType: 0\n  m_EdgeRadius: 0\n"

// What the bake does where a composite's merging isn't plain, and what it says of an export it hasn't or that's old.
// As Unity's own 2D physics has them (the Physics2D project's Tilemap2D scene holds each to Unity's twin): a tilemap set
// to merge into a CompositeCollider2D that's turned off has its own shapes, its tiles', and the composite none; a
// tilemap or a box set to merge with no composite on its body (no Rigidbody2D at all) has its own. Said, each of its
// object: a tilemap whose export is older than its scene (carried as it was exported), and a composite the editor hasn't
// exported, in the scene and in a prefab (its merged tilemap not said again). A player's build of the same is an error
// for the composite not exported, and the bake fails.
PURR_TEST(unity_own_physics2d_composites_off_alone_and_said)
{
    char *root = scratch("composites");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.3.27f1\n");
    static const char first[] =
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_LEVEL(1, "Unmerged", "  - component: {fileID: 102}\n  - component: {fileID: 103}\n  - component: {fileID: 104}\n",
                " []", "0", "0")
        A_UNITY_BODY_2D(102, 100, "2")
        A_TILEMAP(103, 100, "1")
        A_COMPOSITE_OFF(104, 100, "1")
        A_LEVEL(2, "Lone", "  - component: {fileID: 202}\n", " []", "0", "40")
        A_TILEMAP(202, 200, "1")
        A_LEVEL(3, "LoneBox", "  - component: {fileID: 302}\n", " []", "0", "80")
        A_BOX(302, 300) "  m_CompositeOperation: 1\n";
    static const char second[] =
        A_LEVEL(4, "Stale", "  - component: {fileID: 402}\n", " []", "0", "120")
        A_TILEMAP(402, 400, "0")
        A_LEVEL(5, "Bare", "  - component: {fileID: 502}\n  - component: {fileID: 503}\n", " []", "0", "160")
        A_UNITY_BODY_2D(502, 500, "2")
        A_COMPOSITE(503, 500, "1");
    static char level[sizeof first + sizeof second];
    snprintf(level, sizeof level, "%s%s", first, second);
    put(root, "Assets/Level.unity", level);
    put(root, "Assets/Level.unity.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000b01\n");
    put(root, "Assets/Ledge.prefab", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
                                     A_LEVEL(1, "Ledge", "  - component: {fileID: 102}\n  - component: {fileID: 103}\n"
                                                         "  - component: {fileID: 104}\n", " []", "0", "0")
                                     A_UNITY_BODY_2D(102, 100, "2") A_TILEMAP(103, 100, "1") A_COMPOSITE(104, 100, "1"));
    put(root, "Assets/Ledge.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000b02\n");
    // A tile a meter wide below each object's origin, as Unity's GetShapes gives a tilemap's own
    static const char tile[] = "PURRSHAPES2D 1\np 0 4 1 -1 1 0 0 0 0 -1\n";
    // ...and the composite saved off, as the editor exports it, which Unity keeps on: its tilemap merged
    put(root, "Library/Purr/meshes/7e570000000000000000000000000b01_104.shapes2d", tile);
    put(root, "Library/Purr/meshes/7e570000000000000000000000000b01_202.shapes2d", tile);
    put(root, "Library/Purr/meshes/7e570000000000000000000000000b01_402.shapes2d", tile);
    // ...the stale one exported an hour before its scene was saved
    char *scene = path_join(root, "Assets/Level.unity");
    char *stale = path_join(root, "Library/Purr/meshes/7e570000000000000000000000000b01_402.shapes2d");
    const int64_t saved = sys_mtime(scene);
    struct test_utimbuf times = {(time_t)(saved - 3600), (time_t)(saved - 3600)};
    test_utime(stale, &times);
    free(stale);
    free(scene);
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    const char *baked = text_of(&s, "Assets/Level.unity");
    PURR_REQUIRE(baked != NULL);
    static const char square[] = "Box2D.Polygon { points = [float2(1, -1), float2(1, 0), float2(0, 0), float2(0, -1)], friction = 0.4 };\n";
    // The composite saved off: on, as Unity 6000.3 keeps it (Tilemap2DTests' Unmerged level, whose crate rests on Unity's
    // merged shapes), so its shapes, exported, and none of the tilemap's own
    PURR_CHECK(has(baked, "    entity Unmerged // Unmerged\n"));
    PURR_CHECK(has(strstr(baked, "entity Unmerged"), square));
    PURR_CHECK(has(s.meshes, "7e570000000000000000000000000b01 104 shapes2d\n"));
    PURR_CHECK(lacks(s.meshes, "7e570000000000000000000000000b01 103 shapes2d\n"));
    // Set to merge with no composite: their own shapes
    PURR_CHECK(has(strstr(baked, "entity Lone //"), square));
    PURR_CHECK(has(s.meshes, "7e570000000000000000000000000b01 202 shapes2d\n"));
    PURR_CHECK(has(strstr(baked, "entity LoneBox"), "Box2D.Box"));
    // The stale export: carried, and said
    PURR_CHECK(has(strstr(baked, "entity Stale"), square));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Stale (\"Stale\") has a TilemapCollider2D whose shapes were "
                         "exported before its scene or prefab last changed, so the simulation uses the old ones. "
                         "Build in the editor to update them\n"));
    // The composite not exported: left out, said, and listed for the editor
    PURR_CHECK(lacks(baked, "entity Bare"));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Bare (\"Bare\") has a CompositeCollider2D whose shapes the "
                         "editor hasn't exported yet, so it's left out of this build. The editor will export them and "
                         "rebuild. If you use purr alone, build in the editor first\n"));
    PURR_CHECK(has(s.meshes, "7e570000000000000000000000000b01 503 shapes2d\n"));
    // The prefab's composite: said once, of the composite
    PURR_CHECK(has(said, "Assets/Ledge.prefab: warning: Ledge (\"\") has a CompositeCollider2D whose shapes the editor "
                         "hasn't exported yet, so it's left out of this build. "));
    PURR_CHECK(lacks(said, "Assets/Ledge.prefab: warning: Ledge (\"\") has a TilemapCollider2D"));
    PURR_CHECK(has(s.meshes, "7e570000000000000000000000000b02 104 shapes2d\n"));
    PURR_CHECK(lacks(s.meshes, "7e570000000000000000000000000b02 103 shapes2d\n"));
    PURR_CHECK(lacks(said, "Unmerged"));
    PURR_CHECK(lacks(said, "Lone"));
    PURR_CHECK(lacks(said, "error"));
    unity_sources_free(&s);

    // A player's build: the composite not exported is an error, and nothing is built
    unity_assets_set_meshes(true);
    const bool read = bake_saying(assets, box2d, 1, &s, said, sizeof said);
    unity_assets_set_meshes(false);
    PURR_CHECK(!read);
    PURR_CHECK(has(said, "Assets/Level.unity: error: Bare (\"Bare\") has a CompositeCollider2D whose shapes the "
                         "editor hasn't exported. Build the game in the editor, then build the player again (on a "
                         "build server, first run the editor with -executeMethod "
                         "PurrNet.Cheetah.Editor.PurrBuild.Batch)\n"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// An instance of the prefab `guid`, the PrefabInstance `id` of a scene or a prefab, a root there
#define AN_INSTANCE(id, guid) \
    "--- !u!1001 &" #id "\nPrefabInstance:\n  m_ObjectHideFlags: 0\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n" \
    "    m_Modifications: []\n    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " guid ", type: 3}\n"

// A TilemapCollider2D in a prefab is the shapes the editor exported of the prefab, for what code spawns; and where the
// prefab is an instance, in another prefab and by that in a scene, the shapes exported of that place, by its ID in that
// file, as Unity numbers it (the instance's ID ^ the object's in the prefab): its tiles may be painted over there. An
// instance's export older than the prefab it's of is said at the scene, though the scene is older.
PURR_TEST(unity_own_physics2d_tilemaps_in_prefabs)
{
    char *root = scratch("tilemap_prefabs");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.3.27f1\n");
    put(root, "Assets/Wall.prefab", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
                                    A_LEVEL(1, "Wall", "  - component: {fileID: 102}\n", " []", "0", "0") A_TILEMAP(102, 100, "0"));
    put(root, "Assets/Wall.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000d01\n");
    put(root, "Assets/Room.prefab", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
                                    AN_INSTANCE(9000, "7e570000000000000000000000000d01"));
    put(root, "Assets/Room.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000d02\n");
    put(root, "Assets/Level.unity", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
                                    AN_INSTANCE(70000, "7e570000000000000000000000000d02"));
    put(root, "Assets/Level.unity.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000d03\n");
    // One tile in the prefab, another place's in the room, and another in the level
    char in_room[96], in_level[96], line[96];
    const int room_id = 9000 ^ 102, level_id = 70000 ^ room_id;
    snprintf(in_room, sizeof in_room, "Library/Purr/meshes/7e570000000000000000000000000d02_%d.shapes2d", room_id);
    snprintf(in_level, sizeof in_level, "Library/Purr/meshes/7e570000000000000000000000000d03_%d.shapes2d", level_id);
    put(root, "Library/Purr/meshes/7e570000000000000000000000000d01_102.shapes2d", "PURRSHAPES2D 1\np 0 4 1 -1 1 0 0 0 0 -1\n");
    put(root, in_room, "PURRSHAPES2D 1\np 0 4 2 -1 2 0 1 0 1 -1\n");
    put(root, in_level, "PURRSHAPES2D 1\np 0 4 3 -1 3 0 2 0 2 -1\n");
    // The level's export an hour older than the prefab, and the level's and the room's files two
    static const char *const files[] = {"Assets/Level.unity", "Assets/Room.prefab"};
    char *wall = path_join(root, "Assets/Wall.prefab");
    const int64_t saved = sys_mtime(wall);
    free(wall);
    for (int i = 0; i < 3; i++) {
        char *path = path_join(root, i < 2 ? files[i] : in_level);
        const time_t at = (time_t)(saved - (i < 2 ? 7200 : 3600));
        struct test_utimbuf times = {at, at};
        test_utime(path, &times);
        free(path);
    }
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    static const struct { const char *file, *has; } each[] = {
        {"Assets/Wall.prefab", "Box2D.Polygon { points = [float2(1, -1), float2(1, 0), float2(0, 0), float2(0, -1)], friction = 0.4 };\n"},
        {"Assets/Room.prefab", "Box2D.Polygon { points = [float2(2, -1), float2(2, 0), float2(1, 0), float2(1, -1)], friction = 0.4 };\n"},
        {"Assets/Level.unity", "Box2D.Polygon { points = [float2(3, -1), float2(3, 0), float2(2, 0), float2(2, -1)], friction = 0.4 };\n"},
    };
    for (size_t i = 0; i < sizeof each / sizeof each[0]; i++) {
        const char *baked = text_of(&s, each[i].file);
        PURR_REQUIRE(baked != NULL);
        PURR_CHECK(has(baked, each[i].has));
    }
    PURR_CHECK(has(s.meshes, "7e570000000000000000000000000d01 102 shapes2d\n"));
    snprintf(line, sizeof line, "7e570000000000000000000000000d02 %d shapes2d\n", room_id);
    PURR_CHECK(has(s.meshes, line));
    snprintf(line, sizeof line, "7e570000000000000000000000000d03 %d shapes2d\n", level_id);
    PURR_CHECK(has(s.meshes, line));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Wall (\"Wall\") has a TilemapCollider2D whose shapes were exported "
                         "before its scene or prefab last changed, so the simulation uses the old ones. Build in the "
                         "editor to update them\n"));
    PURR_CHECK(lacks(said, "Assets/Wall.prefab: "));
    PURR_CHECK(lacks(said, "Assets/Room.prefab: "));
    PURR_CHECK(lacks(said, "error"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A BoxCollider2D with Auto Tiling on object `object`, of a sprite with these borders (x left, y bottom, z right, w top),
// pivot and size, which its renderer draws at `drawn` as `mode` says (0 Simple, 1 Sliced, 2 Tiled)
#define A_TILED_BOX(id, object, offset, size, border, pivot, sprite, drawn, mode) \
    "--- !u!61 &" #id "\nBoxCollider2D:\n  m_GameObject: {fileID: " #object "}\n  m_Enabled: 1\n  m_Density: 1\n" \
    "  m_Offset: " offset "\n" AUTO_TILING(border, pivot, sprite, drawn, mode) "  m_Size: " size "\n  m_EdgeRadius: 0\n"
#define AUTO_TILING(border, pivot, sprite, drawn, mode) DRAWN_AS(border, pivot, sprite, drawn, mode) "  m_AutoTiling: 1\n"
#define DRAWN_AS(border, pivot, sprite, drawn, mode) \
    "  m_SpriteTilingProperty:\n    border: " border "\n    pivot: " pivot "\n    oldSize: " sprite "\n    newSize: " drawn "\n" \
    "    adaptiveTilingThreshold: 0.5\n    drawMode: " mode "\n    adaptiveTiling: 0\n"
#define NO_BORDER "{x: 0, y: 0, z: 0, w: 0}"
// An instance in a scene of the prefab `guid`, whose object `of` has another `path` there
#define A_CHANGED(id, guid, of, path, value) \
    "--- !u!1001 &" #id "\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n" \
    "    - target: {fileID: " #of ", guid: " guid ", type: 3}\n      propertyPath: " path "\n      value: " value "\n" \
    "      objectReference: {fileID: 0}\n    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " guid ", type: 3}\n"
#define DRAWN_WIDE "m_SpriteTilingProperty.newSize.x"

// A BoxCollider2D with Auto Tiling is as large as its sprite is drawn, Sliced or Tiled, not the one sprite its own Size
// says (#385). What Unity 6000.3.27f1 made of each object below is beside its check
PURR_TEST(unity_own_physics2d_auto_tiling)
{
    char *root = scratch("tiling");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.3.27f1\n");
    static const char first[] =
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_LEVEL(1, "Floor", "  - component: {fileID: 102}\n", " []", "0", "0")
        A_TILED_BOX(102, 100, "{x: 0, y: 0}", "{x: 1, y: 1}", NO_BORDER, "{x: 0.5, y: 0.5}", "{x: 1, y: 1}", "{x: 10, y: 1}", "2")
        A_LEVEL(2, "Corner", "  - component: {fileID: 202}\n", " []", "0", "20")
        A_TILED_BOX(202, 200, "{x: 0.5, y: 0.5}", "{x: 1, y: 1}", NO_BORDER, "{x: 0, y: 0}", "{x: 1, y: 1}", "{x: 10, y: 1}", "2")
        A_LEVEL(3, "Side", "  - component: {fileID: 302}\n", " []", "0", "40")
        A_TILED_BOX(302, 300, "{x: 0.5, y: 0}", "{x: 2, y: 1}", "{x: 0.25, y: 0, z: 0.5, w: 0}", "{x: 0.25, y: 0.5}", "{x: 2, y: 1}", "{x: 10, y: 1}", "1");
    static const char second[] =
        A_LEVEL(4, "Border", "  - component: {fileID: 402}\n", " []", "0", "60")
        A_TILED_BOX(402, 400, "{x: 0.05, y: 0}", "{x: 0.8, y: 0.8}", "{x: 0.25, y: 0.25, z: 0.25, w: 0.25}", "{x: 0.5, y: 0.5}", "{x: 1, y: 1}", "{x: 2.5, y: 1}", "2")
        A_LEVEL(5, "Gaps", "  - component: {fileID: 502}\n", " []", "0", "80")
        A_TILED_BOX(502, 500, "{x: 0.05, y: 0}", "{x: 0.8, y: 0.8}", NO_BORDER, "{x: 0.5, y: 0.5}", "{x: 1, y: 1}", "{x: 2.5, y: 1}", "2")
        A_LEVEL(6, "Simple", "  - component: {fileID: 602}\n", " []", "0", "100")
        A_TILED_BOX(602, 600, "{x: 0, y: 0}", "{x: 1, y: 1}", NO_BORDER, "{x: 0.5, y: 0.5}", "{x: 1, y: 1}", "{x: 10, y: 1}", "0")
        A_LEVEL(7, "Spike", "  - component: {fileID: 702}\n", " []", "0", "120")
        A_POLYGON(702, 700, "    - - {x: 0, y: 0}\n      - {x: 1, y: 0}\n      - {x: 0, y: 1}\n")
        AUTO_TILING(NO_BORDER, "{x: 0.5, y: 0.5}", "{x: 1, y: 1}", "{x: 3, y: 1}", "2");
    static const char third[] =
        A_LEVEL(8, "Frame", "  - component: {fileID: 802}\n", " []", "0", "140")
        A_TILED_BOX(802, 800, "{x: 0, y: 0}", "{x: 0.3, y: 1}", "{x: 0.1, y: 0, z: 0.2, w: 0}", "{x: 0.5, y: 0.5}", "{x: 0.3, y: 1}", "{x: 3, y: 1}", "2")
        A_LEVEL(9, "Mirrored", "  - component: {fileID: 902}\n", " []", "0", "160")
        A_TILED_BOX(902, 900, "{x: 0.5, y: 0}", "{x: 2, y: 1}", "{x: 0.25, y: 0, z: 0.5, w: 0}", "{x: 0.25, y: 0.5}", "{x: 2, y: 1}", "{x: -10, y: 1}", "1")
        A_CHANGED(9001, "7e570000000000000000000000000d02", 102, DRAWN_WIDE, "8")
        A_CHANGED(9002, "7e570000000000000000000000000d04", 102, DRAWN_WIDE, "2.5")
        A_CHANGED(9003, "7e570000000000000000000000000d05", 102, DRAWN_WIDE, "3")
        A_CHANGED(9004, "7e570000000000000000000000000d05", 102, "m_IsTrigger", "1");
    static const char fourth[] =
        A_CHANGED(9005, "7e570000000000000000000000000d05", 102, DRAWN_WIDE, "2")
        A_CHANGED(9006, "7e570000000000000000000000000d02", 102, "m_Size.x", "0.5")
        A_CHANGED(9007, "7e570000000000000000000000000d02", 102, "m_Offset.x", "0.25")
        A_CHANGED(9008, "7e570000000000000000000000000d07", 102, "m_AutoTiling", "1");
    static char scene[sizeof first + sizeof second + sizeof third + sizeof fourth];
    snprintf(scene, sizeof scene, "%s%s%s%s", first, second, third, fourth);
    put(root, "Assets/Level.unity", scene);
    put(root, "Assets/Level.unity.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000d01\n");
    put(root, "Assets/Plank.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_LEVEL(1, "Plank", "  - component: {fileID: 102}\n", " []", "0", "0")
        A_TILED_BOX(102, 100, "{x: 0, y: 0}", "{x: 1, y: 1}", NO_BORDER, "{x: 0.5, y: 0.5}", "{x: 1, y: 1}", "{x: 4, y: 1}", "2"));
    put(root, "Assets/Plank.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000d02\n");
    put(root, "Assets/Step.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_LEVEL(1, "Step", "  - component: {fileID: 102}\n", " []", "0", "0")
        A_TILED_BOX(102, 100, "{x: 0.05, y: 0}", "{x: 0.8, y: 0.8}", NO_BORDER, "{x: 0.5, y: 0.5}", "{x: 1, y: 1}", "{x: 1, y: 1}", "2"));
    put(root, "Assets/Step.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000d04\n");
    put(root, "Assets/Thorn.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_LEVEL(1, "Thorn", "  - component: {fileID: 102}\n", " []", "0", "0")
        A_POLYGON(102, 100, "    - - {x: 0, y: 0}\n      - {x: 1, y: 0}\n      - {x: 0, y: 1}\n")
        AUTO_TILING(NO_BORDER, "{x: 0.5, y: 0.5}", "{x: 1, y: 1}", "{x: 2, y: 1}", "2"));
    put(root, "Assets/Thorn.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000d05\n");
    put(root, "Assets/Beam.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_LEVEL(1, "Beam", "  - component: {fileID: 102}\n", " []", "0", "0")
        "--- !u!61 &102\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Density: 1\n  m_Offset: {x: 0, y: 0}\n"
        DRAWN_AS(NO_BORDER, "{x: 0.5, y: 0.5}", "{x: 1, y: 1}", "{x: 4, y: 1}", "2")
        "  m_AutoTiling: 0\n  m_Size: {x: 0.8, y: 1}\n  m_EdgeRadius: 0\n");
    put(root, "Assets/Beam.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000d07\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    const char *level = text_of(&s, "Assets/Level.unity");
    PURR_REQUIRE(level != NULL);
    // (-5, -0.5)..(5, 0.5)
    PURR_CHECK(has(strstr(level, "entity Floor"), "type = Box2D.BodyType.Static };\n        Box2D.Box { size = float2(10, 1), friction = 0.4 };\n"));
    // Drawn from its corner: (0, 0)..(10, 1)
    PURR_CHECK(has(strstr(level, "entity Corner"), "position = float2(20, 0) };\n"
                                                   "        Box2D.Box { size = float2(10, 1), offset = float2(5, 0.5), friction = 0.4 };\n"));
    // Its pivot a quarter from the left, and drawn from there: (-2.5, -0.5)..(7.5, 0.5)
    PURR_CHECK(has(strstr(level, "entity Side"), "position = float2(40, 0) };\n"
                                                 "        Box2D.Box { size = float2(10, 1), offset = float2(2.5, 0), friction = 0.4 };\n"));
    // Smaller than the sprite, in from its borders as far as on the one sprite: (-1.1, -0.4)..(1.2, 0.4)
    PURR_CHECK(has(strstr(level, "entity Border"), "position = float2(60, 0) };\n"
                                                   "        Box2D.Box { size = float2(2.29999995, 0.800000012), offset = float2(0.0500000007, 0), friction = 0.4 };\n"));
    // ...with no borders a box a tile, the last cut off: -1.1..-0.3, -0.1..0.7 and 0.9..1.25. Here one round them all, said
    PURR_CHECK(has(strstr(level, "entity Gaps"), "position = float2(80, 0) };\n"
                                                 "        Box2D.Box { size = float2(2.3499999, 0.800000012), offset = float2(0.075000003, 0), friction = 0.4 };\n"));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Gaps (\"Gaps\") has a BoxCollider2D with Auto Tiling that covers only part "
                         "of its sprite, so its shape isn't quite Unity's: it's one box, with no gaps between the tiles. Set its "
                         "Size to the whole sprite's, or turn Auto Tiling off and set its Size and Offset yourself\n"));
    // Not drawn to a size of its own: (-0.5, -0.5)..(0.5, 0.5)
    PURR_CHECK(has(strstr(level, "entity Simple"), "position = float2(100, 0) };\n        Box2D.Box { friction = 0.4 };\n"));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Spike (\"Spike\") has a PolygonCollider2D with Auto Tiling, which isn't "
                         "supported, so its shape isn't tiled or stretched with its sprite. Turn Auto Tiling off and draw its path "
                         "around the whole sprite\n"));
    // Borders that fill the sprite, 0.3 less 0.1 and 0.2, are what's drawn, with no gap between them: (-1.5, -0.5)..(1.5, 0.5)
    PURR_CHECK(has(strstr(level, "entity Frame"), "position = float2(140, 0) };\n        Box2D.Box { size = float2(3, 1), friction = 0.4 };\n"));
    // Side's sprite drawn to a width below zero is mirrored about its pivot: (-7.5, -0.5)..(2.5, 0.5)
    PURR_CHECK(has(strstr(level, "entity Mirrored"), "position = float2(160, 0) };\n"
                                                     "        Box2D.Box { size = float2(10, 1), offset = float2(-2.5, 0), friction = 0.4 };\n"));
    // An instance whose sprite is drawn wider than its prefab's is said of where it is so: not one that's as its prefab, or
    // that says the prefab's own value again
    PURR_CHECK(has(strstr(level, "entity Step"), "Box2D.Box { size = float2(2.3499999, 0.800000012), offset = float2(0.075000003, 0), "));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Step (\"Step\") has a BoxCollider2D with Auto Tiling that covers only part "));
    PURR_CHECK(has(said, "Assets/Thorn.prefab: warning: Thorn (\"\") has a PolygonCollider2D with Auto Tiling, "));
    PURR_CHECK(times(said, "Assets/Level.unity: warning: Thorn (\"Thorn\") has a PolygonCollider2D with Auto Tiling, ") == 1);
    // ...and so is one whose box is smaller there, or beside its sprite's middle, or tiled where its prefab's isn't
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Plank (\"Plank#1\") has a BoxCollider2D with Auto Tiling that covers only part "));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Plank (\"Plank#2\") has a BoxCollider2D with Auto Tiling that covers only part "));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Beam (\"Beam\") has a BoxCollider2D with Auto Tiling that covers only part "));
    PURR_CHECK(times(said, "warning") == 8);
    PURR_CHECK(lacks(said, "error"));
    // A prefab of 4 meters, 8 where the scene's own is: (-4, -0.5)..(4, 0.5)
    PURR_CHECK(has(text_of(&s, "Assets/Plank.prefab"), "    Box2D.Box { size = float2(4, 1), friction = 0.4 };\n"));
    PURR_CHECK(has(strstr(level, "entity Plank"), "        Box2D.Box { size = float2(8, 1), friction = 0.4 };\n"));
    unity_sources_free(&s);
    // Code that asks for its size gets the whole box's, where Unity gives it the one sprite's: said, and of an instance drawn
    // at another size too
    kicker_facts(root, "\"UnityColliderSized2D\"", "");
    kicker_prefab(root, "Sized", "7e570000000000000000000000000d03", "  - component: {fileID: 104}\n",
                  A_TILED_BOX(104, 100, "{x: 0.5, y: 0.5}", "{x: 1, y: 1}", NO_BORDER, "{x: 0, y: 0}", "{x: 1, y: 1}", "{x: 10, y: 1}", "2"));
    put(root, "Assets/Other.unity", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_CHANGED(9001, "7e570000000000000000000000000d03", 104, DRAWN_WIDE, "6"));
    put(root, "Assets/Other.unity.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000d06\n");
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    const char *sized = text_of(&s, "Assets/Sized.prefab");
    PURR_CHECK(has(sized, "UnityBoxCollider2DShape { size = float2(10, 1) }"));
    PURR_CHECK(has(sized, "Box2D.PolygonAt { points = [float2(10, 0), float2(10, 1), float2(0, 1), float2(0, 0)] }"));
    PURR_CHECK(has(text_of(&s, "Assets/Other.unity"), "UnityBoxCollider2DShape { size = float2(6, 1) }"));
    PURR_CHECK(times(said, "has a BoxCollider2D with Auto Tiling whose size your code uses, so in the match its size is the whole box's, "
                           "where Unity's is one sprite's. Turn Auto Tiling off and set its Size and Offset yourself\n") == 2);
    PURR_CHECK(has(said, "Assets/Other.unity: warning: ") && lacks(said, "may use"));
    unity_sources_free(&s);
    // ...and where code may ask any object's, of the first in each file: the two scenes', and the prefabs' drawn wide
    kicker_facts(root, "", ",\n  \"sizesEveryCollider2D\": true");
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Floor (\"Floor\") has a BoxCollider2D with Auto Tiling whose size your code may use, "));
    PURR_CHECK(times(said, "whose size your code may use, ") == 4);
    PURR_CHECK(lacks(said, "your code uses"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A SpriteRenderer as Unity 6000.3.27f1 saves it, but for what the bake doesn't read
#define A_SPRITE(id, object, mode, size) \
    "--- !u!212 &" #id "\nSpriteRenderer:\n  m_GameObject: {fileID: " #object "}\n  m_Enabled: 1\n" \
    "  m_Sprite: {fileID: 21300000, guid: 7e5700000000000000000000000000aa, type: 3}\n  m_Color: {r: 1, g: 1, b: 1, a: 1}\n" \
    "  m_DrawMode: " mode "\n  m_Size: " size "\n  m_AdaptiveModeThreshold: 0.5\n  m_SpriteTileMode: 0\n"
// An instance of a prefab whose object 100 is named `name` there, with `changes` (A_CHANGE) and the components `removed`
#define A_COPY(id, guid, name, changes, removed) \
    "--- !u!1001 &" #id "\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n" \
    A_CHANGE(guid, 100, "m_Name", name) changes "    m_RemovedComponents:" removed "\n" \
    "  m_SourcePrefab: {fileID: 100100000, guid: " guid ", type: 3}\n"
#define A_CHANGE(guid, of, path, value) A_REFERENCE(guid, of, path, value, "{fileID: 0}")
#define A_REFERENCE(guid, of, path, value, to) \
    "    - target: {fileID: " #of ", guid: " guid ", type: 3}\n      propertyPath: " path "\n      value: " value "\n" \
    "      objectReference: " to "\n"
#define PLANK "7e570000000000000000000000000e02"
#define FLAT "7e570000000000000000000000000e03"
#define GROUP "7e570000000000000000000000000e04"
#define WIDE "7e570000000000000000000000000e05"
#define SLAB "7e570000000000000000000000000e06"
#define BARB "7e570000000000000000000000000e07"
#define BRICK "7e570000000000000000000000000e0a"

// Auto Tiling follows how the object's SpriteRenderer draws: a prefab's copy whose renderer was changed has the change on the
// renderer alone, its collider's own document still the prefab's (#598). What Unity 6000.0.85f2, 6000.3.27f1 and 7000.0.0b2
// made of each is what its check has
PURR_TEST(unity_own_physics2d_auto_tiling_by_the_renderer)
{
    char *root = scratch("tiling_renderer");
    put(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.3.27f1\n");
    put(root, "Assets/Plank.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_LEVEL(1, "Plank", "  - component: {fileID: 103}\n  - component: {fileID: 102}\n", " []", "0", "0")
        A_SPRITE(103, 100, "2", "{x: 24, y: 1}")
        A_TILED_BOX(102, 100, "{x: 0, y: 0}", "{x: 1, y: 1}", NO_BORDER, "{x: 0.5, y: 0.5}", "{x: 1, y: 1}", "{x: 24, y: 1}", "2"));
    put(root, "Assets/Plank.prefab.meta", "fileFormatVersion: 2\nguid: " PLANK "\n");
    put(root, "Assets/Flat.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_LEVEL(1, "Flat", "  - component: {fileID: 103}\n  - component: {fileID: 102}\n", " []", "0", "0")
        A_SPRITE(103, 100, "0", "{x: 1, y: 1}")
        A_TILED_BOX(102, 100, "{x: 0, y: 0}", "{x: 1, y: 1}", NO_BORDER, "{x: 0.5, y: 0.5}", "{x: 1, y: 1}", "{x: 1, y: 1}", "0"));
    put(root, "Assets/Flat.prefab.meta", "fileFormatVersion: 2\nguid: " FLAT "\n");
    // A prefab with a Plank in it, 8 wide, and a variant of Plank, 30 wide
    put(root, "Assets/Group.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_LEVEL(1, "Group", "", "\n  - {fileID: 901}", "0", "0")
        "--- !u!4 &901 stripped\nTransform:\n  m_CorrespondingSourceObject: {fileID: 101, guid: " PLANK ", type: 3}\n"
        "  m_PrefabInstance: {fileID: 900}\n"
        "--- !u!1001 &900\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 101}\n    m_Modifications:\n"
        A_CHANGE(PLANK, 103, "m_Size.x", "8") "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " PLANK ", type: 3}\n");
    put(root, "Assets/Group.prefab.meta", "fileFormatVersion: 2\nguid: " GROUP "\n");
    put(root, "Assets/Wide.prefab", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_COPY(900, PLANK, "Wide", A_CHANGE(PLANK, 103, "m_Size.x", "30"), " []"));
    put(root, "Assets/Wide.prefab.meta", "fileFormatVersion: 2\nguid: " WIDE "\n");
    // One that covers part of its sprite, and a polygon: neither is tiled as they are
    put(root, "Assets/Slab.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_LEVEL(1, "Slab", "  - component: {fileID: 103}\n  - component: {fileID: 102}\n", " []", "0", "0")
        A_SPRITE(103, 100, "2", "{x: 1, y: 1}")
        A_TILED_BOX(102, 100, "{x: 0.05, y: 0}", "{x: 0.8, y: 0.8}", NO_BORDER, "{x: 0.5, y: 0.5}", "{x: 1, y: 1}", "{x: 1, y: 1}", "2"));
    put(root, "Assets/Slab.prefab.meta", "fileFormatVersion: 2\nguid: " SLAB "\n");
    put(root, "Assets/Barb.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_LEVEL(1, "Barb", "  - component: {fileID: 103}\n  - component: {fileID: 102}\n", " []", "0", "0")
        A_SPRITE(103, 100, "0", "{x: 1, y: 1}")
        A_POLYGON(102, 100, "    - - {x: 0, y: 0}\n      - {x: 1, y: 0}\n      - {x: 0, y: 1}\n")
        AUTO_TILING(NO_BORDER, "{x: 0.5, y: 0.5}", "{x: 1, y: 1}", "{x: 1, y: 1}", "0"));
    put(root, "Assets/Barb.prefab.meta", "fileFormatVersion: 2\nguid: " BARB "\n");
    put(root, "Assets/Brick.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_LEVEL(1, "Brick", "  - component: {fileID: 102}\n", " []", "0", "0")
        "--- !u!61 &102\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Density: 1\n  m_Offset: {x: 0, y: 0}\n"
        DRAWN_AS(NO_BORDER, "{x: 0.5, y: 0.5}", "{x: 1, y: 1}", "{x: 1, y: 1}", "0")
        "  m_AutoTiling: 0\n  m_Size: {x: 1, y: 1}\n  m_EdgeRadius: 0\n");
    put(root, "Assets/Brick.prefab.meta", "fileFormatVersion: 2\nguid: " BRICK "\n");
    static const char head[] = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
    static const char *const copies[] = {
        A_COPY(9001, PLANK, "Narrow", A_CHANGE(PLANK, 103, "m_Size.x", "12"), " []"),
        A_COPY(9002, PLANK, "Sliced", A_CHANGE(PLANK, 103, "m_Size.x", "12") A_CHANGE(PLANK, 103, "m_DrawMode", "1"), " []"),
        A_COPY(9003, PLANK, "Simple", A_CHANGE(PLANK, 103, "m_DrawMode", "0"), " []"),
        A_COPY(9004, PLANK, "Off", A_CHANGE(PLANK, 103, "m_Enabled", "0") A_CHANGE(PLANK, 103, "m_Size.x", "12"), " []"),
        A_COPY(9005, PLANK, "High", A_CHANGE(PLANK, 103, "m_Size.y", "3"), " []"),
        A_COPY(9006, PLANK, "Mirrored", A_CHANGE(PLANK, 103, "m_FlipX", "1") A_CHANGE(PLANK, 103, "m_Size.x", "12"), " []"),
        // As Unity saves one changed before its scene is saved the first time: on both
        A_COPY(9007, PLANK, "Both", A_CHANGE(PLANK, 103, "m_Size.x", "12") A_CHANGE(PLANK, 102, DRAWN_WIDE, "12"), " []"),
        // ...and the renderer changed again later: the collider's is the older
        A_COPY(9008, PLANK, "Later", A_CHANGE(PLANK, 103, "m_Size.x", "6") A_CHANGE(PLANK, 102, DRAWN_WIDE, "12"), " []"),
        // Without the renderer, or a sprite for it to draw, the collider's own counts
        A_COPY(9009, PLANK, "Bare", A_CHANGE(PLANK, 103, "m_Size.x", "12") A_CHANGE(PLANK, 102, DRAWN_WIDE, "10"), "\n    - {fileID: 103, guid: " PLANK ", type: 3}"),
        A_COPY(9010, PLANK, "Blank", A_CHANGE(PLANK, 103, "m_Size.x", "12") A_REFERENCE(PLANK, 103, "m_Sprite", "", "{fileID: 0}"), " []"),
        A_COPY(9011, PLANK, "Other", A_CHANGE(PLANK, 103, "m_Size.x", "12")
               A_REFERENCE(PLANK, 103, "m_Sprite", "", "{fileID: 21300000, guid: 7e5700000000000000000000000000ab, type: 3}"), " []"),
        A_COPY(9012, FLAT, "Tiled", A_CHANGE(FLAT, 103, "m_DrawMode", "2") A_CHANGE(FLAT, 103, "m_Size.x", "12"), " []"),
        // (Unity numbers the Plank's 100 and 103 in those 900 ^ 100 and 900 ^ 103)
        A_COPY(9013, GROUP, "Group", A_CHANGE(GROUP, 992, "m_Name", "Grouped"), " []"),
        A_COPY(9014, GROUP, "Group", A_CHANGE(GROUP, 992, "m_Name", "Regrouped") A_CHANGE(GROUP, 995, "m_Size.x", "10"), " []"),
        A_COPY(9015, WIDE, "", A_CHANGE(WIDE, 992, "m_Name", "Widened"), " []"),
        A_COPY(9016, SLAB, "Gaps", A_CHANGE(SLAB, 103, "m_Size.x", "2.5"), " []"),
        A_COPY(9017, SLAB, "Red", A_CHANGE(SLAB, 103, "m_Color.g", "0") A_CHANGE(SLAB, 103, "m_Size.x", "1"), " []"),
        A_COPY(9018, BARB, "Barbs", A_CHANGE(BARB, 103, "m_DrawMode", "2") A_CHANGE(BARB, 103, "m_Size.x", "3"), " []"),
        // An object of the scene's alone whose collider's own is older
        A_LEVEL(2, "Own", "  - component: {fileID: 203}\n  - component: {fileID: 202}\n", " []", "0", "0")
        A_SPRITE(203, 200, "2", "{x: 14, y: 1}")
        A_TILED_BOX(202, 200, "{x: 0, y: 0}", "{x: 1, y: 1}", NO_BORDER, "{x: 0.5, y: 0.5}", "{x: 1, y: 1}", "{x: 24, y: 1}", "2"),
        // A renderer the scene adds to a copy, whose Auto Tiling it turns on
        A_COPY(9019, BRICK, "Added", A_CHANGE(BRICK, 102, "m_AutoTiling", "1"), " []")
        "--- !u!1 &9020 stripped\nGameObject:\n  m_CorrespondingSourceObject: {fileID: 100, guid: " BRICK ", type: 3}\n"
        "  m_PrefabInstance: {fileID: 9019}\n"
        A_SPRITE(9021, 9020, "2", "{x: 9, y: 1}"),
    };
    static char scene[24000];
    strcpy(scene, head);
    for (size_t i = 0; i < sizeof copies / sizeof copies[0]; i++) strcat(scene, copies[i]);
    put(root, "Assets/Level.unity", scene);
    put(root, "Assets/Level.unity.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000e01\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    const char *level = text_of(&s, "Assets/Level.unity");
    PURR_REQUIRE(level != NULL);
    static const struct {
        const char *name, *size; // NULL for 1 by 1, the package's own
    } wide[] = {{"Narrow", "12, 1"}, {"Sliced", "12, 1"}, {"Simple", NULL}, {"Off", "12, 1"}, {"High", "24, 3"}, {"Mirrored", "12, 1"},
                {"Both", "12, 1"}, {"Later", "6, 1"}, {"Bare", "10, 1"}, {"Blank", "24, 1"}, {"Other", "12, 1"}, {"Tiled", "12, 1"},
                {"Grouped", "8, 1"}, {"Regrouped", "10, 1"}, {"Widened", "30, 1"}, {"Own", "14, 1"}, {"Added", "9, 1"}};
    for (size_t i = 0; i < sizeof wide / sizeof wide[0]; i++) {
        char entity[64], box[128];
        snprintf(entity, sizeof entity, "entity %s ", wide[i].name);
        if (wide[i].size) snprintf(box, sizeof box, "Box2D.Box { size = float2(%s), friction = 0.4 };", wide[i].size);
        else snprintf(box, sizeof box, "Box2D.Box { friction = 0.4 };");
        const char *at = strstr(level, entity), *made = at ? strstr(at, "Box2D.Box") : NULL;
        PURR_CHECK(at != NULL);
        PURR_CHECK(made && strncmp(made, box, strlen(box)) == 0);
        if (!made || strncmp(made, box, strlen(box)) != 0) printf("    %s has %.60s\n", wide[i].name, made ? made : "no box");
    }
    PURR_CHECK(has(text_of(&s, "Assets/Plank.prefab"), "Box2D.Box { size = float2(24, 1), friction = 0.4 };"));
    PURR_CHECK(has(text_of(&s, "Assets/Wide.prefab"), "Box2D.Box { size = float2(30, 1), friction = 0.4 };"));
    // What the match can't make of one is said where the renderer makes it so
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Gaps (\"Gaps\") has a BoxCollider2D with Auto Tiling that covers only part of its sprite"));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Barbs (\"Barbs\") has a PolygonCollider2D with Auto Tiling, which isn't supported"));
    PURR_CHECK(times(said, "warning") == 2);
    PURR_CHECK(lacks(said, "error"));
    unity_sources_free(&s);
    // Where code sizes it, what the code starts from is as wide too
    kicker_facts(root, "\"UnityColliderSized2D\"", "");
    kicker_prefab(root, "Sized", "7e570000000000000000000000000e08", "  - component: {fileID: 103}\n  - component: {fileID: 104}\n",
                  A_SPRITE(103, 100, "2", "{x: 10, y: 1}")
                  A_TILED_BOX(104, 100, "{x: 0, y: 0}", "{x: 1, y: 1}", NO_BORDER, "{x: 0.5, y: 0.5}", "{x: 1, y: 1}", "{x: 10, y: 1}", "2"));
    put(root, "Assets/Other.unity", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_CHANGED(9001, "7e570000000000000000000000000e08", 103, "m_Size.x", "6"));
    put(root, "Assets/Other.unity.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000e09\n");
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    const char *other = text_of(&s, "Assets/Other.unity");
    PURR_CHECK(has(other, "UnityBoxCollider2DShape { size = float2(6, 1) }"));
    PURR_CHECK(has(other, "Box2D.PolygonAt { points = [float2(3, -0.5), float2(3, 0.5), float2(-3, 0.5), float2(-3, -0.5)] }"));
    PURR_CHECK(has(said, "Assets/Other.unity: warning: ") && has(said, "whose size your code uses"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// A prefab's copy whose Material is set to None has none, not its prefab's
PURR_TEST(unity_own_physics2d_a_copys_material_of_none)
{
    char *root = scratch("none");
    put(root, "Assets/Ice.physicsMaterial2D", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!62 &6200000\n"
                                              "PhysicsMaterial2D:\n  m_Name: Ice\n  friction: 0.05\n  bounciness: 0.5\n");
    put(root, "Assets/Ice.physicsMaterial2D.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000f03\n");
    put(root, "Assets/Puck.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_LEVEL(1, "Puck", "  - component: {fileID: 102}\n", " []", "0", "0")
        A_CIRCLE(102, 100, "  m_Material: {fileID: 6200000, guid: 7e570000000000000000000000000f03, type: 2}\n"));
    put(root, "Assets/Puck.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000f02\n");
    put(root, "Assets/Level.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_COPY(9001, "7e570000000000000000000000000f02", "Icy", "", " []")
        A_COPY(9002, "7e570000000000000000000000000f02", "Plain", A_REFERENCE("7e570000000000000000000000000f02", 102, "m_Material", "", "{fileID: 0}"), " []"));
    put(root, "Assets/Level.unity.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000f01\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[4096];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    const char *level = text_of(&s, "Assets/Level.unity");
    PURR_REQUIRE(level != NULL);
    const char *icy = strstr(level, "entity Icy"), *plain = strstr(level, "entity Plain");
    PURR_REQUIRE(icy && plain);
    PURR_CHECK(times(level, "Box2D.Circle { friction = 0.05, bounce = 0.5 };\n") == 1 && strstr(icy, "friction = 0.05") < plain);
    PURR_CHECK(has(plain, "Box2D.Circle { friction = 0.4 };\n"));
    PURR_CHECK(lacks(said, "warning") && lacks(said, "error"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}

// PurrRigidbody2D opts its Box2D.Body into rewind history via m_Rewind: 1.
PURR_TEST(unity_own_physics2d_rewind)
{
    char *root = scratch("rewind2d");
    put(root, "Assets/Level.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_LEVEL(1, "Target", "  - component: {fileID: 102}\n  - component: {fileID: 103}\n", " []", "0", "0")
        "--- !u!114 &102\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 100}\n  m_BodyType: 0\n  m_Simulated: 1\n  m_Mass: 1\n  m_Rewind: 1\n"
        A_CIRCLE(103, 100, "")
        A_LEVEL(2, "Plain", "  - component: {fileID: 202}\n  - component: {fileID: 203}\n", " []", "0", "5")
        "--- !u!114 &202\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 200}\n  m_BodyType: 0\n  m_Simulated: 1\n  m_Mass: 1\n  m_Rewind: 0\n"
        A_CIRCLE(203, 200, ""));
    put(root, "Assets/Level.unity.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000c01\n");
    char *assets = path_join(root, "Assets");
    unity_sources s;
    static char said[4096];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    const char *baked = text_of(&s, "Assets/Level.unity");
    PURR_REQUIRE(baked != NULL);
    PURR_CHECK(has(strstr(baked, "entity Target"), "Box2D.Body { angularDamping = 0.05, rewind = true };\n"));
    PURR_CHECK(has(strstr(baked, "entity Plain"), "Box2D.Body { angularDamping = 0.05 };\n"));
    PURR_CHECK(lacks(strstr(baked, "entity Plain"), "rewind"));
    PURR_CHECK(lacks(said, "warning"));
    PURR_CHECK(lacks(said, "error"));
    unity_sources_free(&s);
    free(assets);
    free(root);
}
