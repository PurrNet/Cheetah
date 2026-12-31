// Bodies and colliders under objects whose scales flip or are uneven, in a Unity project's game, for each package's game
// (box3d/test/unity_flipped.purr, box2d/test/unity_flipped.purr). The numbers are Unity's own, measured in 6000.0 with a
// Rigidbody and a Rigidbody2D: a body is turned as transform.rotation is, which is the other way around the axes of a parent
// that's flipped. Where its colliders are is by rays at each face of a box, and in 2D by Collider2D.GetShapes.
//
// Under a parent at (1, 0, 0), turned by (10, 40, -20) and scaled: a body at (1, 2, 3), turned by (10, 20, 30) and scaled
// (1, 1.5, 1), with a box; a box on a child of it, at (0, 5, 1) and turned by 25 about z; and a box with no Rigidbody. In 2D
// the same in the plane, the parent turned by 40 and the body by 20. Under an uneven parent a turn makes another shape of a
// box, but not while the physics turns it.

#include <math.h>
#include <stdio.h>

#include "unity_flipped.h"
#include "purr_test.h"

static purr_world world;

#if UNITY_GLUE_3D
#define NAME box3d_in_unity_under_a_flipped_object_is_where_unity_has_it
#define BODY purr_get_Box3D_Body
#define PLACED Box3D_Body
enum { AXES = 3 };
typedef float turn_type[4];
typedef struct { float middle[3], size[3], turn[4]; } shape_type;
#else
#define NAME box2d_in_unity_under_a_flipped_object_is_where_unity_has_it
#define BODY purr_get_Box2D_Body
#define PLACED Box2D_Body
enum { AXES = 2 };
typedef float turn_type; // In degrees
typedef float shape_type[4][2]; // Its corners
#endif
#define NAMED_TEST(name) PURR_TEST(name) // NAME expanded first

static const struct {
    const char *said;
    float position[AXES];
    turn_type rotation;
    shape_type box, part, still;
    // Once code put the body at (4, 5, 6), turned by (40, -25, 65): its object's localPosition and localRotation
    float put_place[3];
    turn_type put_turn;
    shape_type put_box, put_part;
    // After transform.Rotate(0, 30, 0) of it and of the box with no Rigidbody, in 2D Rotate(0, 0, 30)
    turn_type turned;
    shape_type turned_box, turned_part, turned_still;
    shape_type scaled_box, scaled_part, scaled_still; // ...and both scaled (1, 1.6, 1)
} unity[] = {
#if UNITY_GLUE_3D
    {"even",
     {4.314518f, 0.993067f, 1.424009f}, {0.248997f, 0.435984f, -0.004788f, 0.864809f},
     {{4.708937f, 1.425968f, 1.205709f}, {1.0f, 2.999998f, 2.999998f}, {0.248997f, 0.435984f, -0.004788f, 0.864809f}},
     {{7.120132f, 7.775806f, 5.135816f}, {1.089302f, 2.821391f, 2.999998f}, {0.337459f, 0.371757f, 0.182505f, 0.845346f}},
     {{-2.107767f, 4.794207f, 7.700898f}, {1.0f, 3.0f, 3.0f}, {0.248997f, 0.435984f, -0.004788f, 0.864809f}},
     {-3.536224f, 5.158676f, 5.557263f}, {0.015319f, -0.533426f, 0.717788f, 0.447218f},
     {{3.717334f, 5.468541f, 6.301986f}, {1.0f, 2.999999f, 3.0f}, {0.17234f, -0.350946f, 0.555362f, 0.733968f}},
     {{-3.912621f, 7.2392f, 5.823791f}, {1.089302f, 2.821391f, 2.999998f}, {0.092296f, -0.379928f, 0.701057f, 0.596368f}},
     {0.022729f, -0.149023f, 0.581043f, 0.79979f},
     {{3.789104f, 5.582731f, 6.081085f}, {1.0f, 2.999999f, 2.999998f}, {0.022729f, -0.149023f, 0.581043f, 0.79979f}},
     {{-3.750956f, 7.751812f, 5.930543f}, {1.089303f, 2.821393f, 3.0f}, {-0.010064f, -0.15041f, 0.740377f, 0.655071f}},
     {{-2.337211f, 4.888928f, 7.627612f}, {1.0f, 3.000001f, 3.0f}, {0.241752f, 0.644958f, 0.059821f, 0.722501f}},
     {{3.765702f, 5.590822f, 6.077666f}, {1.000001f, 3.200001f, 3.000002f}, {0.022729f, -0.149023f, 0.581043f, 0.79979f}},
     {{-4.260055f, 7.927863f, 5.856142f}, {1.107164f, 2.985673f, 3.000002f}, {-0.010064f, -0.15041f, 0.740377f, 0.655071f}},
     {{-2.331576f, 4.910828f, 7.638276f}, {1.0f, 3.200001f, 3.0f}, {0.241752f, 0.644958f, 0.059821f, 0.722501f}}},
    {"mirrored",
     {2.951178f, 1.666717f, 2.723046f}, {0.025993f, 0.180645f, -0.449753f, 0.874308f},
     {{2.984527f, 2.278028f, 2.848785f}, {1.0f, 3.0f, 2.999999f}, {0.025993f, 0.180645f, -0.449753f, 0.874308f}},
     {{9.55094f, 6.57471f, 2.81966f}, {1.089303f, 2.821392f, 2.999999f}, {-0.013721f, 0.181989f, -0.628327f, 0.756239f}},
     {{9.801229f, -1.090216f, -3.646405f}, {1.0f, 3.0f, 3.0f}, {0.025993f, 0.180645f, -0.449753f, 0.874308f}},
     {3.536224f, 5.158675f, 5.557264f}, {0.015319f, 0.533426f, -0.717788f, 0.447217f},
     {{3.580514f, 4.774269f, 5.595398f}, {1.0f, 2.999999f, 2.999999f}, {0.17234f, -0.350946f, 0.555362f, 0.733968f}},
     {{-4.007711f, 6.756679f, 5.332713f}, {1.089303f, 2.821393f, 2.999999f}, {0.244213f, -0.305326f, 0.383338f, 0.836772f}},
     {0.310206f, -0.528953f, 0.491834f, 0.618127f},
     {{3.670614f, 4.981474f, 5.469162f}, {1.0f, 3.0f, 2.999999f}, {0.310206f, -0.528953f, 0.491834f, 0.618127f}},
     {{-3.970128f, 6.639668f, 4.798669f}, {1.089303f, 2.821393f, 3.0f}, {0.417339f, -0.449274f, 0.346388f, 0.709927f}},
     {{9.76362f, -1.090283f, -3.902476f}, {1.0f, 3.0f, 3.0f}, {-0.091297f, -0.051798f, -0.441156f, 0.891271f}},
     {{3.647212f, 4.989568f, 5.465742f}, {1.0f, 3.2f, 3.0f}, {0.310206f, -0.528953f, 0.491834f, 0.618127f}},
     {{-4.479223f, 6.815717f, 4.724267f}, {1.107164f, 2.985674f, 3.000001f}, {0.417339f, -0.449274f, 0.346388f, 0.709927f}},
     {{9.783517f, -1.075431f, -3.905403f}, {1.0f, 3.2f, 3.0f}, {-0.091297f, -0.051798f, -0.441156f, 0.891271f}}},
    {"flipped twice",
     {1.483616f, -2.034951f, 3.102431f}, {-0.040703f, 0.219366f, 0.078301f, 0.971644f},
     {{1.101625f, -2.471262f, 3.335542f}, {1.000001f, 3.000003f, 3.000003f}, {-0.040703f, 0.219366f, 0.078301f, 0.971643f}},
     {{2.980551f, -9.997963f, 4.518201f}, {1.089304f, 2.821397f, 3.000003f}, {0.007741f, 0.222976f, 0.286747f, 0.931664f}},
     {{7.918329f, -5.839505f, -3.159648f}, {1.0f, 3.000001f, 3.000001f}, {-0.040703f, 0.219366f, 0.078301f, 0.971643f}},
     {3.536225f, -5.158675f, 5.557264f}, {-0.015319f, 0.533426f, 0.717787f, 0.447218f},
     {{4.282664f, 4.53146f, 5.698014f}, {1.0f, 3.0f, 3.0f}, {0.17234f, -0.350946f, 0.555362f, 0.733968f}},
     {{11.26513f, 1.475224f, 7.564755f}, {1.089303f, 2.821395f, 3.0f}, {0.092296f, -0.379928f, 0.701057f, 0.596368f}},
     {0.310206f, -0.528953f, 0.491834f, 0.618127f},
     {{4.372765f, 4.738665f, 5.571779f}, {1.0f, 3.0f, 3.0f}, {0.310206f, -0.528953f, 0.491834f, 0.618127f}},
     {{11.30271f, 1.358212f, 7.030712f}, {1.089303f, 2.821394f, 3.000001f}, {0.188366f, -0.583555f, 0.613962f, 0.497023f}},
     {{7.873069f, -5.858871f, -3.413741f}, {1.0f, 3.0f, 3.0f}, {-0.01905f, -0.039589f, 0.086167f, 0.995312f}},
     {{4.396166f, 4.730574f, 5.575199f}, {1.000001f, 3.200002f, 3.000002f}, {0.310206f, -0.528953f, 0.491834f, 0.618127f}},
     {{11.81181f, 1.182163f, 7.105114f}, {1.107164f, 2.985675f, 3.000003f}, {0.188366f, -0.583555f, 0.613962f, 0.497023f}},
     {{7.87732f, -5.883482f, -3.412623f}, {1.0f, 3.2f, 3.0f}, {-0.01905f, -0.039589f, 0.086167f, 0.995312f}}},
    {"uneven and flipped",
     {2.829257f, 1.100831f, -3.269859f}, {-0.040703f, 0.219366f, 0.078301f, 0.971644f},
     {{3.575425f, 1.357879f, -3.843308f}, {2.399934f, 3.904094f, 2.39611f}, {-0.040703f, 0.219366f, 0.078301f, 0.971643f}},
     {{-1.386189f, 10.64352f, 0.211463f}, {1.676134f, 5.351693f, 2.39611f}, {0.007741f, 0.222976f, 0.286747f, 0.931664f}},
     {{-16.87469f, 11.4626f, 15.64226f}, {2.399934f, 3.904095f, 2.39611f}, {-0.040703f, 0.219366f, 0.078301f, 0.971643f}},
     {-1.178741f, 5.158675f, -11.11453f}, {-0.015319f, 0.533426f, 0.717788f, 0.447218f},
     {{4.043818f, 5.818975f, 6.528245f}, {2.399933f, 3.904093f, 2.396109f}, {0.17234f, -0.350946f, 0.555362f, 0.733968f}},
     {{-6.657044f, 3.884762f, 3.522879f}, {1.676133f, 5.351692f, 2.396109f}, {0.092296f, -0.379928f, 0.701058f, 0.596368f}},
     {0.310206f, -0.528953f, 0.491834f, 0.618127f},
     {{3.877371f, 5.471565f, 6.845143f}, {2.399934f, 3.904094f, 2.396111f}, {0.310206f, -0.528953f, 0.491834f, 0.618127f}},
     {{-8.939676f, 11.84679f, 14.43532f}, {1.676134f, 5.351694f, 2.396111f}, {0.188366f, -0.583555f, 0.613963f, 0.497023f}},
     {{-17.08994f, 11.5956f, 15.9973f}, {2.399933f, 3.904093f, 2.396109f}, {-0.01905f, -0.039589f, 0.086167f, 0.995312f}},
     {{2.728512f, 5.700343f, 7.243292f}, {1.905712f, 5.069003f, 3.030679f}, {0.310206f, -0.528953f, 0.491834f, 0.618127f}},
     {{-9.807409f, 12.2285f, 14.98025f}, {3.23968f, 2.401066f, 3.03068f}, {0.188366f, -0.583555f, 0.613963f, 0.497023f}},
     {{-17.10598f, 11.62658f, 16.01271f}, {1.421537f, 4.164365f, 5.331299f}, {-0.01905f, -0.039589f, 0.086167f, 0.995312f}}},
    {"stretched",
     {4.728325f, 0.579888f, -1.00664f}, {0.248997f, 0.435984f, -0.004788f, 0.864809f},
     {{5.480707f, 0.835231f, -1.572683f}, {2.399932f, 3.90409f, 2.396108f}, {0.248997f, 0.435984f, -0.004788f, 0.864809f}},
     {{2.664155f, 9.532442f, 5.03847f}, {1.676133f, 5.351689f, 2.396108f}, {0.337459f, 0.371757f, 0.182505f, 0.845346f}},
     {{-14.9694f, 10.93995f, 17.91289f}, {2.399933f, 3.904091f, 2.396109f}, {0.248997f, 0.435984f, -0.004788f, 0.864809f}},
     {-1.178741f, 5.158676f, 11.11453f}, {0.015319f, -0.533426f, 0.717788f, 0.447217f},
     {{3.931241f, 5.595456f, 6.769668f}, {2.399933f, 3.904092f, 2.396109f}, {0.17234f, -0.350946f, 0.555362f, 0.733968f}},
     {{-5.072491f, 7.03085f, 0.124801f}, {1.676133f, 5.35169f, 2.396109f}, {0.092296f, -0.379928f, 0.701057f, 0.596368f}},
     {0.022729f, -0.149023f, 0.581044f, 0.79979f},
     {{4.086734f, 5.887248f, 6.396166f}, {2.399936f, 3.904096f, 2.396111f}, {0.022729f, -0.149023f, 0.581044f, 0.79979f}},
     {{-10.43565f, 11.43306f, 15.99035f}, {1.676134f, 5.351693f, 2.396111f}, {-0.010064f, -0.15041f, 0.740377f, 0.655071f}},
     {{-15.32201f, 11.11063f, 18.10423f}, {2.399935f, 3.904091f, 2.396109f}, {0.241752f, 0.644958f, 0.059821f, 0.722501f}},
     {{3.268754f, 5.849747f, 6.681731f}, {1.146563f, 5.069005f, 5.308141f}, {0.022729f, -0.149023f, 0.581043f, 0.79979f}},
     {{-11.30339f, 11.81478f, 16.53529f}, {1.858143f, 3.645844f, 5.30814f}, {-0.010064f, -0.15041f, 0.740377f, 0.655071f}},
     {{-15.3331f, 11.14025f, 18.12554f}, {1.421536f, 4.164366f, 5.331299f}, {0.241752f, 0.644958f, 0.059821f, 0.722501f}}},
#else
    {"even",
     {0.480469f, 2.174876f}, 60.0f,
     {{1.954748f, 2.478402f}, {-0.643329f, 3.978402f}, {-1.143329f, 3.112376f}, {1.454748f, 1.612376f}},
     {{-5.069088f, 6.791426f}, {-7.846364f, 7.418891f}, {-7.750519f, 6.317041f}, {-4.973245f, 5.689577f}},
     {{-5.705697f, -3.949475f}, {-8.303774f, -2.449475f}, {-8.803774f, -3.315501f}, {-6.205697f, -4.815501f}},
     {5.512072f, 1.901859f, 0.0f}, 25.00001f,
     {{5.442214f, 5.430862f}, {2.723291f, 6.698717f}, {2.300673f, 5.792409f}, {5.019597f, 4.524555f}},
     {{-1.930799f, 9.115306f}, {-4.752193f, 9.498327f}, {-4.560681f, 8.409024f}, {-1.739287f, 8.026003f}},
     95.00002f,
     {{5.033563f, 6.094245f}, {2.044979f, 5.832777f}, {2.132135f, 4.836582f}, {5.120719f, 5.098051f}},
     {{-3.193875f, 5.598558f}, {-5.828785f, 4.519567f}, {-5.118279f, 3.671959f}, {-2.48337f, 4.75095f}},
     {{-6.054976f, -4.253001f}, {-6.054976f, -3.253001f}, {-9.054976f, -3.253001f}, {-9.054976f, -4.253001f}},
     {{1.920454f, 5.821883f}, {2.00761f, 4.825688f}, {5.195434f, 5.104587f}, {5.108278f, 6.100782f}},
     {{-3.666359f, 5.557222f}, {-6.48184f, 4.462433f}, {-5.729234f, 3.618509f}, {-2.913753f, 4.713297f}},
     {{-5.979976f, -4.253001f}, {-5.979976f, -3.253001f}, {-9.179976f, -3.253001f}, {-9.179976f, -4.253001f}}},
    {"mirrored",
     {-1.05162f, 0.889301f}, 20.0f,
     {{-0.666847f, -0.167853f}, {-1.692908f, 2.651225f}, {-2.6326f, 2.309205f}, {-1.60654f, -0.509873f}},
     {{-3.701561f, 9.71452f}, {-4.770028f, 10.00024f}, {-4.634364f, 7.156202f}, {-3.565897f, 6.870481f}},
     {{6.993598f, 6.260024f}, {5.967537f, 9.079102f}, {5.027844f, 8.737082f}, {6.053905f, 5.918004f}},
     {-5.512072f, 1.901859f, 0.0f}, 335.0f,
     {{5.019596f, 4.524555f}, {2.300673f, 5.792409f}, {1.878055f, 4.886101f}, {4.596978f, 3.618247f}},
     {{-4.114165f, 9.36658f}, {-5.071721f, 8.813095f}, {-2.964751f, 6.897985f}, {-2.007196f, 7.451469f}},
     35.0f,
     {{4.645274f, 4.078454f}, {2.924544f, 6.53591f}, {2.105392f, 5.962333f}, {3.826122f, 3.504878f}},
     {{-0.843783f, 12.83865f}, {-1.949792f, 12.8381f}, {-1.082659f, 10.12608f}, {0.023351f, 10.12663f}},
     {{6.934415f, 9.163692f}, {5.949607f, 9.337341f}, {5.428663f, 6.382918f}, {6.413471f, 6.20927f}},
     {{4.688292f, 4.017017f}, {2.852847f, 6.638304f}, {2.033695f, 6.064728f}, {3.86914f, 3.443441f}},
     {{-1.195549f, 13.34103f}, {-2.3258f, 13.37509f}, {-1.354699f, 10.51459f}, {-0.224449f, 10.48053f}},
     {{6.956121f, 9.286794f}, {5.971313f, 9.460442f}, {5.415639f, 6.309057f}, {6.400447f, 6.135409f}}},
    {"flipped twice",
     {1.519531f, -2.174876f}, 60.0f,
     {{3.143329f, -3.112376f}, {0.545252f, -1.612376f}, {0.045252f, -2.478402f}, {2.643329f, -3.978402f}},
     {{9.750519f, -6.317041f}, {6.973244f, -5.689576f}, {7.069087f, -6.791425f}, {9.846362f, -7.41889f}},
     {{10.80377f, 3.315501f}, {8.205697f, 4.815501f}, {7.705697f, 3.949475f}, {10.30377f, 2.449475f}},
     {-5.512072f, -1.901859f, 0.0f}, 25.00001f,
     {{5.699327f, 4.207591f}, {2.980403f, 5.475445f}, {2.557786f, 4.569138f}, {5.276709f, 3.301283f}},
     {{12.56068f, 1.590976f}, {9.739286f, 1.973997f}, {9.930798f, 0.884694f}, {12.75219f, 0.501673f}},
     95.00002f,
     {{5.867865f, 5.163418f}, {2.879281f, 4.901949f}, {2.966437f, 3.905755f}, {5.955021f, 4.167223f}},
     {{13.11828f, 6.328041f}, {10.48337f, 5.24905f}, {11.19387f, 4.401442f}, {13.82878f, 5.480433f}},
     {{11.05498f, 3.253001f}, {11.05498f, 4.253001f}, {8.054976f, 4.253001f}, {8.054976f, 3.253001f}},
     {{2.804566f, 4.895413f}, {2.891722f, 3.899218f}, {6.079545f, 4.178117f}, {5.99239f, 5.174312f}},
     {{13.72923f, 6.381491f}, {10.91375f, 5.286702f}, {11.66636f, 4.442777f}, {14.48184f, 5.537566f}},
     {{11.17998f, 3.253001f}, {11.17998f, 4.253001f}, {7.979976f, 4.253001f}, {7.979976f, 3.253001f}}},
    {"uneven and flipped",
     {2.012558f, 3.460452f}, 60.0f,
     {{5.516035f, 5.466678f}, {1.345943f, 5.647599f}, {-0.59375f, 3.573528f}, {3.576343f, 3.392606f}},
     {{-5.503811f, 6.42665f}, {-10.9227f, 4.837539f}, {-11.79948f, 2.919562f}, {-6.380591f, 4.508672f}},
     {{-17.4653f, -13.81695f}, {-21.63539f, -13.63603f}, {-23.57508f, -15.7101f}, {-19.40499f, -15.89102f}},
     {1.837357f, 1.901859f, 0.0f}, 25.00001f,
     {{7.315291f, 7.30394f}, {3.145299f, 7.120725f}, {1.393755f, 4.885491f}, {5.563747f, 5.068706f}},
     {{-3.746289f, 7.299815f}, {-9.006054f, 5.244464f}, {-9.712335f, 3.257369f}, {-4.452569f, 5.31272f}},
     95.00002f,
     {{7.324224f, 8.016338f}, {0.570597f, 4.595624f}, {-0.221017f, 2.862054f}, {6.53261f, 6.282768f}},
     {{-11.04748f, -0.991402f}, {-17.83745f, -5.556898f}, {-17.12779f, -6.405219f}, {-10.33783f, -1.839722f}},
     {{-17.53861f, -12.88892f}, {-24.05956f, -15.84334f}, {-25.04437f, -17.66969f}, {-18.52342f, -14.71527f}},
     {{7.493064f, 8.101856f}, {0.289196f, 4.453094f}, {-0.502418f, 2.719524f}, {6.70145f, 6.368286f}},
     {{-12.11521f, -1.532206f}, {-19.31323f, -6.304383f}, {-18.50844f, -7.104515f}, {-11.31041f, -2.332337f}},
     {{-17.37559f, -12.81506f}, {-24.33127f, -15.96644f}, {-25.31607f, -17.7928f}, {-18.3604f, -14.64141f}}},
    {"stretched",
     {2.012558f, 3.460452f}, 60.0f,
     {{5.516035f, 5.466678f}, {1.345943f, 5.647599f}, {-0.59375f, 3.573528f}, {3.576343f, 3.392606f}},
     {{-5.503811f, 6.42665f}, {-10.9227f, 4.837539f}, {-11.79948f, 2.919562f}, {-6.380591f, 4.508672f}},
     {{-17.4653f, -13.81695f}, {-21.63539f, -13.63603f}, {-23.57508f, -15.7101f}, {-19.40499f, -15.89102f}},
     {1.837357f, 1.901859f, 0.0f}, 25.00001f,
     {{7.315291f, 7.30394f}, {3.145299f, 7.120725f}, {1.393755f, 4.885491f}, {5.563747f, 5.068706f}},
     {{-3.746289f, 7.299815f}, {-9.006054f, 5.244464f}, {-9.712335f, 3.257369f}, {-4.452569f, 5.31272f}},
     95.00002f,
     {{7.324224f, 8.016338f}, {0.570597f, 4.595624f}, {-0.221017f, 2.862054f}, {6.53261f, 6.282768f}},
     {{-11.04748f, -0.991402f}, {-17.83745f, -5.556898f}, {-17.12779f, -6.405219f}, {-10.33783f, -1.839722f}},
     {{-17.53861f, -12.88892f}, {-24.05956f, -15.84334f}, {-25.04437f, -17.66969f}, {-18.52342f, -14.71527f}},
     {{7.493064f, 8.101856f}, {0.289196f, 4.453094f}, {-0.502418f, 2.719524f}, {6.70145f, 6.368286f}},
     {{-12.11521f, -1.532206f}, {-19.31323f, -6.304383f}, {-18.50844f, -7.104515f}, {-11.31041f, -2.332337f}},
     {{-17.37559f, -12.81506f}, {-24.33127f, -15.96644f}, {-25.31607f, -17.7928f}, {-18.3604f, -14.64141f}}},
#endif
};
enum { KINDS = sizeof unity / sizeof unity[0] };

static purr_entity find(const int kind, const int which)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Case(&world, e)) continue;
        const Case c = purr_get_Case(&world, e);
        if (c.kind == kind && c.which == which) return e;
    }
    return (purr_entity){0};
}

static bool near(const int kind, const char *what, const float *at, const float *wanted, const int count, const float within)
{
    bool same = true;
    for (int i = 0; i < count; i++) same = same && fabsf(at[i] - wanted[i]) <= within;
    if (same) return true;
    printf("    %s, %s is (", unity[kind].said, what);
    for (int i = 0; i < count; i++) printf("%s%g", i ? ", " : "", (double)at[i]);
    printf("), and Unity's (");
    for (int i = 0; i < count; i++) printf("%s%g", i ? ", " : "", (double)wanted[i]);
    printf(")\n");
    return false;
}

#if UNITY_GLUE_3D
static bool turned(const int kind, const char *what, const purr_quaternion q, const float wanted[4])
{
    const float sign = q.value.x * wanted[0] + q.value.y * wanted[1] + q.value.z * wanted[2] + q.value.w * wanted[3] < 0 ? -1.0f : 1.0f;
    const float at[4] = {q.value.x * sign, q.value.y * sign, q.value.z * sign, q.value.w * sign};
    return near(kind, what, at, wanted, 4, 1e-4f);
}
#define BODY_TURN(body) (body).rotation
#define OBJECT_TURN(t) (t).localRotation

static bool shape(const int kind, const int which, const char *what, const shape_type wanted)
{
    const Case c = purr_get_Case(&world, find(kind, which));
    const bool at = near(kind, what, &c.middle.x, wanted.middle, 3, 1e-3f), size = near(kind, what, &c.size.x, wanted.size, 3, 1e-3f);
    return turned(kind, what, c.turn, wanted.turn) && at && size;
}
#else
static bool turned(const int kind, const char *what, const float angle, const float wanted)
{
    const float at = remainderf(angle * 57.29578f - wanted, 360.0f);
    return near(kind, what, &at, &(float){0}, 1, 0.01f);
}
#define BODY_TURN(body) (body).angle
#define OBJECT_TURN(t) (2.0f * atan2f((t).localRotation.value.z, (t).localRotation.value.w))

// Each of Unity's corners is one of the shape's, whichever it starts from
static bool shape(const int kind, const int which, const char *what, const shape_type wanted)
{
    const Case c = purr_get_Case(&world, find(kind, which));
    bool good = purr_list_count(c.corners) == 4;
    for (int i = 0; i < 4 && good; i++) {
        const float *best = purr_list_at(c.corners, 0, sizeof(float[2]));
        for (int j = 1; j < 4; j++) {
            const float *at = purr_list_at(c.corners, j, sizeof(float[2]));
            if (hypotf(at[0] - wanted[i][0], at[1] - wanted[i][1]) < hypotf(best[0] - wanted[i][0], best[1] - wanted[i][1])) best = at;
        }
        good = near(kind, what, best, wanted[i], 2, 1e-3f);
    }
    return good;
}
#endif

NAMED_TEST(NAME)
{
    purr_world_init(&world, 1.0f / 50.0f);
    for (int tick = 0; tick < 4; tick++) purr_world_tick(&world);
    for (int kind = 0; kind < (int)KINDS; kind++) {
        const PLACED at = BODY(&world, find(kind, 0));
        PURR_CHECK(near(kind, "the body's position", &at.position.x, unity[kind].position, AXES, 1e-4f));
        PURR_CHECK(turned(kind, "the body's rotation", BODY_TURN(at), unity[kind].rotation));
        PURR_CHECK(shape(kind, 0, "the body's box", unity[kind].box));
        PURR_CHECK(shape(kind, 1, "the box on its child", unity[kind].part));
        PURR_CHECK(shape(kind, 2, "the box with no Rigidbody", unity[kind].still));
    }
    for (int tick = 4; tick < 9; tick++) purr_world_tick(&world);
    for (int kind = 0; kind < (int)KINDS; kind++) {
        const Transform t = purr_get_Transform(&world, find(kind, 0));
        PURR_CHECK(near(kind, "localPosition of a body put elsewhere", &t.localPosition.x, unity[kind].put_place, 3, 1e-4f));
        PURR_CHECK(turned(kind, "localRotation of a body put elsewhere", OBJECT_TURN(t), unity[kind].put_turn));
        PURR_CHECK(shape(kind, 0, "the box of a body put elsewhere", unity[kind].put_box));
        PURR_CHECK(shape(kind, 1, "the box on the child of a body put elsewhere", unity[kind].put_part));
    }
    for (int tick = 9; tick < 14; tick++) purr_world_tick(&world);
    for (int kind = 0; kind < (int)KINDS; kind++) {
        PURR_CHECK(turned(kind, "the rotation of a body whose object was turned", BODY_TURN(BODY(&world, find(kind, 0))), unity[kind].turned));
        PURR_CHECK(shape(kind, 0, "the box of an object that was turned", unity[kind].turned_box));
        PURR_CHECK(shape(kind, 1, "the box on the child of one", unity[kind].turned_part));
        PURR_CHECK(shape(kind, 2, "the box with no Rigidbody of one", unity[kind].turned_still));
    }
    for (int tick = 14; tick < 19; tick++) purr_world_tick(&world);
    for (int kind = 0; kind < (int)KINDS; kind++) {
        PURR_CHECK(shape(kind, 0, "the box of an object that was scaled", unity[kind].scaled_box));
        PURR_CHECK(shape(kind, 1, "the box on the child of a scaled one", unity[kind].scaled_part));
        PURR_CHECK(shape(kind, 2, "the box with no Rigidbody of a scaled one", unity[kind].scaled_still));
    }
    purr_world_free(&world);
}
