// The colliders a scene's bake wrote that the match can make nothing of, said at build at their objects, whichever engine
// wrote them (compiler/src/baked_shapes.c), with Box3D's own hull (hulls.c). A bake's text is given as Godot's writes one: a
// map that names its host, and each object's name at the end of its line.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../../src/common.h"
#include "../../src/compile.h"
#include "hulls.h"
#include "purr_test.h"
#include "sys.h"

#define SCRATCH PURR_UNITY_SCRATCH "_baked_shapes"

static char said[24][400];
static int said_count, errors;
static void heard(void *user, const diag_severity severity, const loc at, const char *message)
{
    (void)user;
    (void)at;
    if (severity == DIAG_ERROR) printf("  %s\n", message), errors++;
    if (severity != DIAG_WARNING || !(strstr(message, "collides with nothing") || strstr(message, "keeps "))) return;
    if (said_count < 24) snprintf(said[said_count], sizeof said[0], "%s", message);
    said_count++;
}

static bool was_said(const char *line)
{
    for (int i = 0; i < said_count && i < 24; i++) {
        if (strcmp(said[i], line) == 0) return true;
    }
    printf("  never said: %s\n", line);
    return false;
}

// A game of one bake's lines, with a package: `name` is its file under SCRATCH
static bool built(const char *name, const char *package, const char *path, const char *lines, const bool lowered)
{
    char at[600], map[608], text[1 << 16];
    sys_mkdirs(SCRATCH);
    snprintf(at, sizeof at, SCRATCH "/%s.purr", name);
    snprintf(map, sizeof map, "%s.map", at);
    remove(map);
    if (lowered) {
        FILE *f = fopen(map, "wb");
        if (!f) return false;
        fputs("host\tgodot\n1\tres://main.gd\t1\t1\n2\t\t0\t1\n", f);
        fclose(f);
    }
    snprintf(text, sizeof text, "using %s; scene Main { }\nevent(EarlySpawned) Setup(with Main)\n{\n%s}\n", package, lines);
    const compile_input inputs[2] = {{.path = path, .package = package, .builtin_package = true}, {.path = at, .text = text}};
    const char *file = strrchr(name, '/');
    const codegen_options options = {.name = file ? file + 1 : name, .out_dir = SCRATCH, .baked_hulls = box3d_hull_of};
    said_count = errors = 0;
    arena_reset();
    diag_set_sink(heard, NULL);
    const bool ok = compile_inputs(inputs, 2, &options, NULL);
    diag_set_sink(NULL, NULL);
    arena_reset();
    if (!ok || errors) printf("  the game of %s wasn't built\n", name);
    return ok;
}

PURR_TEST(baked_shapes_3d_that_collide_with_nothing_are_said_at_their_objects)
{
#define BODY "    Spawn(Box3D.Body { type = Box3D.BodyType.Static }, "
    PURR_REQUIRE(built("baked3d", "Box3D", PURR_BOX3D_PACKAGE "/box3d.purr",
        BODY "Box3D.Box { size = float3(1.0, -2.0, 1.0) }); // Level/Mirrored\n"
        BODY "Box3D.Sphere { radius = 0.0 }); // Level/Dot\n"
        BODY "Box3D.HullCollider { vertices = [float3(0,0,0), float3(1,0,0), float3(1,0,1), float3(0,0,1)] }); // Level/Quad\n"
        BODY "Box3D.HullCollider { vertices = [float3(0,0,0), float3(1,0,0), float3(1,0,1), float3(0,1,1)], scale = float3(1.0, 0.0, 1.0) }); // Level/Pressed\n"
        BODY "Box3D.HullCollider { vertices = [float3(0,0,0), float3(1,0,0), float3(1,0,1)] }); // Level/Three\n"
        BODY "Box3D.HullCollider { vertices = [float3(0,0,0), float3(1,0,0), float3(1,0,1), float3(0,1,1)], offset = float3(1000000, 0, 0) }); // Level/Far\n"
        BODY "Box3D.MeshCollider { vertices = [float3(0,0,0), float3(1,0,0), float3(1,0,1)], indices = [0, 1, 2, 0] }); // Level/Torn\n"
        BODY "Box3D.HeightFieldCollider { heights = [0.0, 0.0, 0.0], columns = 2, rows = 2 }); // Level/Ground's height map\n"
        // Made, off, or its points are its code's to give
        BODY "Box3D.HullCollider { vertices = [float3(0,0,0), float3(1,0,0), float3(1,0,1), float3(0,1,1)] }); // Level/Whole\n"
        BODY "Box3D.Sphere { radius = 0.0, off = true }); // Level/Off\n"
        BODY "Box3D.MeshCollider); // Level/Later\n"
        BODY "Box3D.Capsule { radius = 0.5, height = 1.0, offset = float3(0.0, -1.0, 0.0) }); // Level/Fine\n", true));
    PURR_CHECK(was_said("the box of Level/Mirrored collides with nothing: its size is -2. Set it to more than 0, and at most 1000000"));
    PURR_CHECK(was_said("the sphere of Level/Dot collides with nothing: its radius is 0. Set it to more than 0, and at most 1000000"));
    PURR_CHECK(was_said("the convex hull of Level/Quad collides with nothing: its points are all on one plane or closer than Box3D tells apart. "
                        "Give it some depth, or use a box"));
    PURR_CHECK(was_said("the convex hull of Level/Pressed collides with nothing: its scale is 0. Set it to a number other than 0"));
    PURR_CHECK(was_said("the convex hull of Level/Three collides with nothing: it has 3 points, and takes 4 or more"));
    PURR_CHECK(was_said("the convex hull of Level/Far collides with nothing: a point of it is more than 1000000 from its object, or isn't a "
                        "number. Bring it nearer"));
    PURR_CHECK(was_said("the mesh of Level/Torn collides with nothing: it has 4 indices, and takes three a triangle"));
    PURR_CHECK(was_said("the height field of Level/Ground's height map collides with nothing: it's 2 by 2 and has 3 heights, not 4. Give it one "
                        "for each"));
    PURR_CHECK(said_count == 8);
#undef BODY
}

PURR_TEST(baked_shapes_2d_that_collide_with_nothing_are_said_at_their_objects)
{
#define BODY "    Spawn(Box2D.Body { type = Box2D.BodyType.Static }, "
    PURR_REQUIRE(built("baked2d", "Box2D", PURR_BOX2D_PACKAGE "/box2d.purr",
        BODY "Box2D.Circle { radius = -1.0 }); // Level/Coin\n"
        BODY "Box2D.Polygon { points = [float2(0,0), float2(1,0)] }); // Level/Line\n"
        BODY "Box2D.Polygon { points = [float2(0,0), float2(1,0), float2(0,1)] }); // Level/Fine\n", true));
    PURR_CHECK(was_said("the circle of Level/Coin collides with nothing: its radius is -1. Set it to more than 0, and at most 1000000"));
    PURR_CHECK(was_said("the polygon of Level/Line collides with nothing: it has 2 points, and takes 3 or more"));
    PURR_CHECK(said_count == 2);
#undef BODY
}

// A hull over Box3D's 128 corners, faces and edges: 400 points on a ball
PURR_TEST(baked_shapes_say_a_hull_cut_down)
{
    static char line[40000];
    size_t n = (size_t)snprintf(line, sizeof line, "    Spawn(Box3D.Body { type = Box3D.BodyType.Static }, Box3D.HullCollider { vertices = [");
    for (int i = 0; i < 400; i++) {
        // Whole numbers on a ball of 1000: a spiral by whole steps of its latitude
        const double z = 1.0 - (2.0 * i + 1.0) / 400.0, r = sqrt(1.0 - z * z), turn = 2.399963229728653 * i;
        n += (size_t)snprintf(line + n, sizeof line - n, "%sfloat3(%d, %d, %d)", i ? ", " : "", (int)(1000 * r * cos(turn)),
                              (int)(1000 * r * sin(turn)), (int)(1000 * z));
    }
    snprintf(line + n, sizeof line - n, "] }); // Level/Ball\n");
    PURR_REQUIRE(built("bakedball", "Box3D", PURR_BOX3D_PACKAGE "/box3d.purr", line, true));
    PURR_CHECK(said_count == 1 && strncmp(said[0], "the convex hull of Level/Ball keeps ", 36) == 0 && strstr(said[0], " of its 400 points"));
    if (said_count) printf("  %s\n", said[0]);
}

// Purr with no map is somebody's own: its place says where, and the end of its line is a comment
PURR_TEST(baked_shapes_of_a_developers_own_line_are_said_at_it)
{
    PURR_REQUIRE(built("own3d", "Box3D", PURR_BOX3D_PACKAGE "/box3d.purr",
        "    Spawn(Box3D.Body, Box3D.Sphere { radius = 0.0 }); // a dot\n", false));
    PURR_CHECK(said_count == 1 && was_said("this sphere collides with nothing: its radius is 0. Set it to more than 0, and at most 1000000"));
}

// A ray that takes a body it starts in goes as a sphere of radius 0 in Godot (purr_lower_ctx.gd): a query's, on nobody
PURR_TEST(baked_shapes_of_a_query_are_no_colliders)
{
    PURR_REQUIRE(built("query3d", "Box3D", PURR_BOX3D_PACKAGE "/box3d.purr",
        "}\nsystem Asks(Physics physics)\n{\n"
        "    if (physics.Cast(Box3D.Sphere { radius = 0.0 }, float3(0, 1, 0), quaternion.identity, float3(0, 0, 0), out var hit)) Debug.Log($\"{hit.point.y}\");\n", true));
    PURR_CHECK(said_count == 0);
}

// Unreal's level has no map: it's the editor's by where it is (PurrBuild.cpp)
PURR_TEST(baked_shapes_of_unreals_level_are_said_at_their_actors)
{
    PURR_REQUIRE(built("Intermediate/PurrSource/level", "Box3D", PURR_BOX3D_PACKAGE "/box3d.purr",
                       "    Spawn(Box3D.Body { type = Box3D.BodyType.Static }, Box3D.Sphere { radius = 0.0 }); // Dot/Sphere\n", false));
    PURR_CHECK(was_said("the sphere of Dot/Sphere collides with nothing: its radius is 0. Set it to more than 0, and at most 1000000"));
}
