// What Unity's Transform members leave under parents whose scales mirror and are uneven, for a game written as simulated
// identities (compiler/csharp/tests/identity-places-flipped, whose lowered Purr this is). Each number is what Unity gave for
// the same objects, measured in Unity 6000.0:
//
//   rig   at (3, -1, 2),       turned (20, 50, -30),  scaled (1.5, -0.75, 2)
//   arm   at (1, 2, -1),       turned (-35, 15, 70),  scaled (-0.5, 1.25, 2),  under the rig
//   doer  at (1, -2, 0.5),     turned (10, 20, 30),   scaled (1, 1.5, -0.5),   under the arm, one for each way (Doer.cs)
//
// And a character with a scale of (-1, 1, 1) that holds a gun turned by 20 degrees about z.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

#define DOERS arch1_Doer_Probe_Transform
#define GUNS arch2_Gun_Holder_Transform
#define WATCHERS arch3_Watcher
#define SHOTS arch4_Shot_Transform
#define AT(arch, component, row) PURR_AT(&world, arch, component, row) // (their names expanded first)

static purr_world world;

typedef struct expected {
    float local_position[3], local_rotation[4], local_scale[3], position[3], rotation[4], scale[3];
    float point[3], unpoint[3], direction[3], undirection[3], vector[3], unvector[3]; // Of (1, 2, 3)
} expected;

// clang-format off
static const expected unity[] = {
    // 0: as it is
    {{1.0f, -2.0f, 0.5f}, {0.12768f, 0.144878f, 0.239298f, 0.951549f}, {1.0f, 1.5f, -0.5f}, {4.575442f, -4.357686f, -1.90623f}, {-0.019723f, 0.559658f, -0.591309f, 0.5803f},
     {-0.927645f, -2.012656f, -1.643474f}, {0.011199f, -1.121818f, 1.68857f}, {6.917995f, 0.044743f, 0.742421f}, {1.015922f, -1.80842f, 3.114084f},
     {3.621066f, 0.790203f, 0.513287f}, {-4.564244f, 3.235867f, 3.5948f}, {4.918014f, -0.948222f, -2.277633f}},
    // 1: rotation = turn
    {{1.0f, -2.0f, 0.5f}, {-0.026433f, 0.372621f, 0.84881f, -0.374134f}, {1.0f, 1.5f, -0.5f}, {4.575442f, -4.357686f, -1.90623f}, {0.17234f, -0.350946f, 0.555362f, 0.733968f},
     {-1.220819f, -3.755218f, -0.916033f}, {10.10141f, -8.212179f, -3.878319f}, {-6.816648f, 0.504921f, 1.960248f}, {0.764347f, -3.270124f, 1.649868f},
     {-3.645129f, 0.699171f, 0.473497f}, {5.525972f, -3.854494f, -1.972088f}, {-4.450756f, 1.611594f, 2.723083f}},
    // 2: eulerAngles = (40, -25, 65)
    {{1.0f, -2.0f, 0.5f}, {-0.026433f, 0.372621f, 0.84881f, -0.374134f}, {1.0f, 1.5f, -0.5f}, {4.575442f, -4.357686f, -1.90623f}, {0.17234f, -0.350946f, 0.555362f, 0.733968f},
     {-1.220819f, -3.755218f, -0.916033f}, {10.10141f, -8.212179f, -3.878319f}, {-6.816648f, 0.504921f, 1.960248f}, {0.764347f, -3.270124f, 1.649868f},
     {-3.645129f, 0.699171f, 0.473497f}, {5.525972f, -3.854494f, -1.972088f}, {-4.450756f, 1.611594f, 2.723083f}},
    // 3: SetPositionAndRotation(v, turn)
    {{6.682168f, 1.528147f, -1.307235f}, {-0.026433f, 0.372621f, 0.84881f, -0.374134f}, {1.0f, 1.5f, -0.5f}, {1.0f, 2.000001f, 3.000001f}, {0.17234f, -0.350946f, 0.555362f, 0.733968f},
     {-1.220819f, -3.755218f, -0.916033f}, {6.525972f, -1.854493f, 1.027914f}, {0.0f, 0.0f, 0.0f}, {0.764347f, -3.270124f, 1.649868f},
     {-3.645129f, 0.699171f, 0.473497f}, {5.525972f, -3.854494f, -1.972088f}, {-4.450756f, 1.611594f, 2.723083f}},
    // 4: rotation *= turn
    {{1.0f, -2.0f, 0.5f}, {-0.073798f, 0.328129f, 0.773868f, 0.536669f}, {1.0f, 1.5f, -0.5f}, {4.575442f, -4.357686f, -1.90623f}, {0.188828f, 0.116164f, -0.201255f, 0.954121f},
     {-2.183171f, -1.021011f, -1.346259f}, {2.629532f, -4.390815f, -4.990501f}, {1.255408f, -4.337125f, -4.050162f}, {-1.310838f, -2.576446f, 2.375633f},
     {0.681368f, -3.06399f, 2.036593f}, {-1.945911f, -0.033129f, -3.084271f}, {-1.119278f, -3.272602f, -2.93714f}},
    // 5: forward = v
    {{1.0f, -2.0f, 0.5f}, {0.241195f, 0.670236f, 0.601968f, 0.360892f}, {1.0f, 1.5f, -0.5f}, {4.575442f, -4.357686f, -1.90623f}, {-0.274657f, 0.153856f, 0.044571f, 0.948106f},
     {-1.466126f, -4.28423f, -0.617042f}, {8.966749f, -10.1591f, 2.02685f}, {-0.51778f, -1.229298f, -13.31656f}, {0.191162f, -0.08674f, 3.735765f},
     {0.0f, 0.0f, 3.741658f}, {4.391306f, -5.801413f, 3.93308f}, {-2.342741f, -0.564466f, -9.230702f}},
    // 6: right = v
    {{1.0f, -2.0f, 0.5f}, {-0.205012f, 0.591868f, 0.732644f, -0.266262f}, {1.0f, 1.5f, -0.5f}, {4.575442f, -4.357686f, -1.90623f}, {0.0f, -0.503627f, 0.335752f, 0.796009f},
     {-1.234084f, -4.939934f, -0.514495f}, {12.159f, -11.06919f, -0.912287f}, {-6.658284f, -0.988466f, 2.424743f}, {-1.603569f, -3.098168f, 1.352749f},
     {-3.741659f, -0.000001f, 0.000001f}, {7.583561f, -6.711504f, 0.993943f}, {-4.615353f, 0.107657f, 4.971623f}},
    // 7: up = v
    {{1.0f, -2.0f, 0.5f}, {-0.227643f, 0.115846f, 0.874411f, 0.41251f}, {1.0f, 1.5f, -0.5f}, {4.575442f, -4.357686f, -1.90623f}, {0.457673f, 0.0f, -0.152558f, 0.875935f},
     {-2.144814f, -1.851125f, -1.088732f}, {1.108167f, -1.996518f, -8.474546f}, {0.0919f, -4.438854f, 3.826116f}, {-1.906905f, -3.207135f, 0.279287f},
     {0.000001f, -3.741658f, 0.0f}, {-3.467276f, 2.361168f, -6.568317f}, {-1.954769f, -3.0769f, 3.088178f}},
    // 8: LookAt(v)
    {{1.0f, -2.0f, 0.5f}, {-0.15587f, 0.854494f, 0.439191f, 0.229467f}, {1.0f, 1.5f, -0.5f}, {4.575442f, -4.357686f, -1.90623f}, {-0.37398f, -0.284744f, -0.121813f, 0.874198f},
     {-1.974988f, -2.244482f, -1.042527f}, {7.559092f, -9.099388f, 1.188427f}, {-4.080218f, -1.260313f, -10.54114f}, {-2.880273f, 0.788501f, 2.254395f},
     {-2.575031f, -0.053676f, 2.7141f}, {2.983648f, -4.741703f, 3.094656f}, {-4.167621f, -1.420066f, -4.733044f}},
    // 9: Translate(v)
    {{0.14577f, -0.902333f, 1.638634f}, {0.12768f, 0.144878f, 0.239298f, 0.951549f}, {1.0f, 1.5f, -0.5f}, {5.591366f, -6.166106f, 1.207853f}, {-0.019723f, 0.559658f, -0.591309f, 0.5803f},
     {-0.927645f, -2.012656f, -1.643474f}, {1.027122f, -2.930239f, 4.802653f}, {7.342399f, -1.05473f, 1.893176f}, {1.015922f, -1.80842f, 3.114084f},
     {3.621066f, 0.790203f, 0.513287f}, {-4.564244f, 3.235867f, 3.5948f}, {4.918014f, -0.948222f, -2.277633f}},
    // 10: Translate(v, arm)
    {{-3.844598f, -0.490884f, 1.959857f}, {0.12768f, 0.144878f, 0.239298f, 0.951549f}, {1.0f, 1.5f, -0.5f}, {3.786288f, -6.96857f, 0.65512f}, {-0.019723f, 0.559658f, -0.591309f, 0.5803f},
     {-0.927645f, -2.012656f, -1.643474f}, {-0.777957f, -3.732703f, 4.24992f}, {10.57459f, -2.468634f, -0.343293f}, {1.015922f, -1.80842f, 3.114084f},
     {3.621066f, 0.790203f, 0.513287f}, {-4.564244f, 3.235867f, 3.5948f}, {4.918014f, -0.948222f, -2.277633f}},
    // 11: Translate(v, Space.World)
    {{6.127014f, -0.989168f, 0.054194f}, {0.12768f, 0.144878f, 0.239298f, 0.951549f}, {1.0f, 1.5f, -0.5f}, {5.575444f, -2.357686f, 1.09377f}, {-0.019723f, 0.559658f, -0.591309f, 0.5803f},
     {-0.927645f, -2.012656f, -1.643474f}, {1.0112f, 0.878181f, 4.68857f}, {1.999981f, 0.992965f, 3.020054f}, {1.015922f, -1.80842f, 3.114084f},
     {3.621066f, 0.790203f, 0.513287f}, {-4.564244f, 3.235867f, 3.5948f}, {4.918014f, -0.948222f, -2.277633f}},
    // 12: Rotate(40, -25, 65)
    {{1.0f, -2.0f, 0.5f}, {0.422143f, -0.257274f, 0.634314f, 0.594349f}, {1.0f, 1.5f, -0.5f}, {4.575442f, -4.357686f, -1.90623f}, {0.403845f, 0.727284f, -0.022196f, 0.554504f},
     {-2.680102f, -0.814171f, -1.166741f}, {3.058817f, -5.150465f, -0.33397f}, {0.730824f, -4.269406f, 5.081047f}, {1.200702f, -3.348931f, -1.158871f},
     {1.406733f, -3.204446f, -1.323872f}, {-1.516625f, -0.792779f, 1.57226f}, {0.490072f, -3.480353f, -0.225454f}},
    // 13: Rotate(40, -25, 65, Space.World)
    {{1.0f, -2.0f, 0.5f}, {0.23199f, 0.42673f, 0.721237f, 0.493861f}, {1.0f, 1.5f, -0.5f}, {4.575442f, -4.357686f, -1.90623f}, {-0.017762f, 0.29807f, -0.022196f, 0.954121f},
     {-1.580648f, -2.822086f, -1.047162f}, {6.453925f, -8.157858f, -0.758224f}, {1.070107f, -3.314384f, -9.410473f}, {0.823875f, -1.881833f, 3.127289f},
     {0.988568f, -1.887153f, 3.075937f}, {1.878483f, -3.800172f, 1.148006f}, {-1.115243f, -2.108968f, -8.063649f}},
    // 14: Rotate(v, 50)
    {{1.0f, -2.0f, 0.5f}, {0.218228f, 0.330023f, 0.551787f, 0.734161f}, {1.0f, 1.5f, -0.5f}, {4.575442f, -4.357686f, -1.90623f}, {-0.027357f, 0.449604f, -0.271606f, 0.850493f},
     {-1.912878f, -1.68361f, -1.260539f}, {3.191538f, -5.215726f, 0.79986f}, {4.791546f, -2.652572f, -6.069842f}, {1.015923f, -1.80842f, 3.114084f},
     {2.774753f, -1.267033f, 2.166883f}, {-1.383904f, -0.858041f, 2.70609f}, {1.961403f, -2.281074f, -6.914414f}},
    // 15: Rotate(v, 50, Space.World)
    {{1.0f, -2.0f, 0.5f}, {0.491939f, 0.306703f, 0.224186f, 0.783371f}, {1.0f, 1.5f, -0.5f}, {4.575442f, -4.357686f, -1.90623f}, {-0.275546f, 0.698416f, -0.271606f, 0.602096f},
     {-1.229668f, -4.056777f, -0.811088f}, {6.097674f, -6.844494f, 5.35046f}, {6.815674f, -0.304501f, -2.314228f}, {3.210882f, -0.831995f, 1.73148f},
     {3.621066f, 0.790203f, 0.513287f}, {1.522232f, -2.486809f, 7.25669f}, {4.423055f, -0.159087f, -5.616561f}},
    // 16: RotateAround((-1, 0, 2), v, 50)
    {{6.566998f, -2.937605f, -1.925395f}, {0.491939f, 0.306703f, 0.224186f, 0.783371f}, {1.0f, 1.5f, -0.5f}, {3.28173f, 0.664879f, -4.823369f}, {-0.275546f, 0.698416f, -0.271606f, 0.602096f},
     {-1.229668f, -4.056777f, -0.811088f}, {4.803962f, -1.82193f, 2.433321f}, {2.837365f, 1.607434f, 5.088823f}, {3.210882f, -0.831995f, 1.73148f},
     {3.621066f, 0.790203f, 0.513287f}, {1.522232f, -2.486809f, 7.25669f}, {4.423055f, -0.159087f, -5.616561f}},
    // 17: position += forward * 2
    {{1.063821f, -2.131916f, 1.079781f}, {0.12768f, 0.144878f, 0.239298f, 0.951549f}, {1.0f, 1.5f, -0.5f}, {5.92117f, -5.635629f, -1.160655f}, {-0.019723f, 0.559658f, -0.591309f, 0.5803f},
     {-0.927645f, -2.012656f, -1.643474f}, {1.356926f, -2.399761f, 2.434146f}, {7.053545f, 0.016829f, 1.904305f}, {1.015922f, -1.80842f, 3.114084f},
     {3.621066f, 0.790203f, 0.513287f}, {-4.564244f, 3.235867f, 3.5948f}, {4.918014f, -0.948222f, -2.277633f}},
    // 18: SetParent(null)
    {{4.575442f, -4.357686f, -1.90623f}, {-0.019723f, 0.559658f, -0.591309f, 0.5803f}, {-0.927645f, -2.012656f, -1.643474f}, {4.575442f, -4.357686f, -1.90623f}, {-0.019723f, 0.559658f, -0.591309f, 0.5803f},
     {-0.927645f, -2.012656f, -1.643474f}, {-1.113497f, -1.757498f, -0.406991f}, {6.91126f, 1.901715f, 2.822785f}, {3.021256f, -2.025406f, -0.877352f},
     {-3.621066f, -0.790203f, 0.513287f}, {-5.68894f, 2.600188f, 1.499239f}, {3.903506f, 0.392617f, -0.312318f}},
    // 19: SetParent(arm)
    {{-0.06793f, 0.405016f, -0.005283f}, {0.205081f, 0.36154f, 0.885187f, 0.208986f}, {-1.585717f, -0.621713f, -0.198962f}, {1.0f, -2.0f, 0.5f}, {0.12768f, 0.144878f, 0.239298f, 0.951549f},
     {1.0f, 1.5f, -0.5f}, {-1.418493f, 1.310957f, -2.062436f}, {3.333853f, 5.103309f, -16.29111f}, {1.003803f, -2.719085f, 2.366212f},
     {-1.18447f, -2.224299f, 2.765778f}, {-2.418493f, 3.310957f, -2.562436f}, {2.408062f, 3.40746f, -14.59983f}},
};
// clang-format on

#define WAYS (int)(sizeof unity / sizeof *unity)

static bool near(float a, float b)
{
    return fabsf(a - b) <= 2e-4f * (1 + fabsf(b));
}

static bool near3(purr_float3 v, const float e[3])
{
    return near(v.x, e[0]) && near(v.y, e[1]) && near(v.z, e[2]);
}

// A rotation and its negative turn the same way
static bool nearq(purr_quaternion q, const float e[4])
{
    const purr_float4 v = q.value;
    return (near(v.x, e[0]) && near(v.y, e[1]) && near(v.z, e[2]) && near(v.w, e[3]))
        || (near(v.x, -e[0]) && near(v.y, -e[1]) && near(v.z, -e[2]) && near(v.w, -e[3]));
}

static void run(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    // The parents are given in the first tick and there from the second. Each doer acts in its third
    for (int i = 0; i < 6; i++) purr_world_tick(&world);
}

PURR_TEST(identity_places_flipped_every_way_leaves_what_unity_does)
{
    run();
    bool seen[WAYS] = {false};
    PURR_REQUIRE(world.DOERS.count == WAYS);
    for (int row = 0; row < WAYS; row++) {
        const Doer d = AT(DOERS, Doer, row);
        const Probe p = AT(DOERS, Probe, row);
        const Transform t = AT(DOERS, Transform, row);
        PURR_REQUIRE(d.way >= 0 && d.way < WAYS && !seen[d.way]);
        seen[d.way] = true;
        const expected *e = &unity[d.way];
        const struct {
            const char *what;
            bool same;
        } checks[] = {
            {"localPosition", near3(t.localPosition, e->local_position)}, {"localRotation", nearq(t.localRotation, e->local_rotation)},
            {"localScale", near3(t.localScale, e->local_scale)}, {"position", near3(p.place, e->position)},
            {"rotation", nearq(p.facing, e->rotation)}, {"lossyScale", near3(p.scale, e->scale)},
            {"TransformPoint", near3(p.point, e->point)}, {"InverseTransformPoint", near3(p.unpoint, e->unpoint)},
            {"TransformDirection", near3(p.direction, e->direction)}, {"InverseTransformDirection", near3(p.undirection, e->undirection)},
            {"TransformVector", near3(p.vector, e->vector)}, {"InverseTransformVector", near3(p.unvector, e->unvector)},
        };
        for (size_t i = 0; i < sizeof checks / sizeof *checks; i++) {
            if (!checks[i].same) fprintf(stderr, "way %d: %s isn't what Unity gives\n", d.way, checks[i].what);
            PURR_CHECK(checks[i].same);
        }
    }
}

// forward, right and up are the rotation's own axes: a scale never flips them
PURR_TEST(identity_places_flipped_axes_are_the_rotations)
{
    run();
    for (int row = 0; row < WAYS; row++) {
        const Probe p = AT(DOERS, Probe, row);
        const purr_float4 q = p.facing.value;
        PURR_CHECK(near3(p.right, (const float[]){1 - 2 * (q.y * q.y + q.z * q.z), 2 * (q.x * q.y + q.z * q.w), 2 * (q.x * q.z - q.y * q.w)}));
        PURR_CHECK(near3(p.up, (const float[]){2 * (q.x * q.y - q.z * q.w), 1 - 2 * (q.x * q.x + q.z * q.z), 2 * (q.y * q.z + q.x * q.w)}));
        PURR_CHECK(near3(p.forward, (const float[]){2 * (q.x * q.z + q.y * q.w), 2 * (q.y * q.z - q.x * q.w), 1 - 2 * (q.x * q.x + q.y * q.y)}));
    }
}

// Turned around with a scale of -1, the character holds the gun the other way up: 340 degrees, and what it shoots flies there.
// Its own code, another's and what it makes in the same tick all read so
PURR_TEST(identity_places_flipped_gun_points_where_its_character_faces)
{
    run();
    const float along[3] = {0.939693f, -0.34202f, 0}, direction[3] = {-0.939693f, 0.34202f, 0};
    PURR_REQUIRE(world.GUNS.count == 1 && world.WATCHERS.count == 1 && world.SHOTS.count == 1);
    const Gun g = AT(GUNS, Gun, 0);
    PURR_CHECK(near(g.angles.x, 0) && near(g.angles.y, 0) && near(g.angles.z, 340));
    PURR_CHECK(near3(g.along, along));
    PURR_CHECK(near3(g.direction, direction));
    const Watcher w = AT(WATCHERS, Watcher, 0);
    PURR_CHECK(near(w.angles.z, 340));
    PURR_CHECK(nearq(w.facing, (const float[]){0, 0, -0.173648f, 0.984808f}));
    PURR_CHECK(near3(w.along, along));
    PURR_CHECK(near3(w.direction, direction));
    PURR_CHECK(near(g.madeAngles.z, 330));
    PURR_CHECK(near3(g.madeDirection, (const float[]){-0.866025f, 0.5f, 0}));
    const Shot s = AT(SHOTS, Shot, 0);
    PURR_CHECK(near(s.angles.z, 330));
}
