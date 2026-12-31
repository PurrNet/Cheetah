// packages/godot, as Godot 4.7.2 answers: what a character's last move left it touching, on the ground and in the air, in
// both dimensions and both motion modes; and the math whose rule is Godot's own.

#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#include "godot.h"
#include "purr/math.h"
#include "purr_test.h"

static purr_world w;

static Seen at(const purr_list list, const int i)
{
    return *(const Seen *)purr_list_at(list, i, sizeof(Seen));
}

static bool near(const float got, const float want)
{
    return purr_abs_f(got - want) < 0.0005f;
}

typedef struct course {
    int floors, walls, airborne; // Moves that ended on a floor, at a wall, and on neither
    int stale;                   // Those that ended on no floor and still had a floor normal
    int kept;                    // Those that ended at no wall, after one, with the wall's normal
    int cleared;                 // ...and with none
    int slidOnNothing;           // Those that met nothing and have a slide collision
} course;

static course seen(const purr_list list)
{
    course c = {0};
    bool walled = false;
    for (int i = 0; i < 100; i++) {
        const Seen s = at(list, i);
        c.floors += s.floor;
        c.walls += s.wall;
        c.airborne += !s.floor && !s.wall;
        c.stale += !s.floor && (s.floorNormal.x != 0.0f || s.floorNormal.y != 0.0f);
        if (!s.wall && walled) (s.wallNormal.x != 0.0f || s.wallNormal.y != 0.0f ? c.kept++ : c.cleared++);
        walled |= s.wall;
        c.slidOnNothing += !s.floor && !s.wall && s.slid > 0;
    }
    return c;
}

static void say(const char *what, const course c)
{
    printf("    %s: %d moves on a floor, %d at a wall, %d in the air; %d stale floors, wall kept %d, cleared %d\n", what, c.floors,
           c.walls, c.airborne, c.stale, c.kept, c.cleared);
}

PURR_TEST(godot_characters_have_the_normals_godot_has)
{
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 101; i++) purr_world_tick(&w);
    const course flat = seen(w.Course.flat), solid = seen(w.Course.solid);
    const course flat_floating = seen(w.Course.flatFloating), solid_floating = seen(w.Course.solidFloating);
    say("2D", flat);
    say("3D", solid);
    say("2D floating", flat_floating);
    say("3D floating", solid_floating);
    PURR_CHECK(flat.floors > 20 && flat.walls > 5 && flat.airborne > 20);
    PURR_CHECK(solid.floors > 20 && solid.walls > 5 && solid.airborne > 20);
    PURR_CHECK(flat_floating.floors == 0 && flat_floating.walls > 20 && flat_floating.airborne > 20);
    PURR_CHECK(solid_floating.floors == 0 && solid_floating.walls > 20 && solid_floating.airborne > 20);
    // get_floor_normal: none after a move that ended on no floor
    PURR_CHECK(flat.stale == 0 && solid.stale == 0 && flat_floating.stale == 0 && solid_floating.stale == 0);
    // get_wall_normal: the last wall's in 2D and Floating, and in 3D a grounded move's own
    PURR_CHECK(flat.kept > 20 && flat.cleared == 0);
    PURR_CHECK(solid.kept == 0 && solid.cleared > 20);
    PURR_CHECK(flat_floating.kept > 20 && flat_floating.cleared == 0);
    PURR_CHECK(solid_floating.kept > 20 && solid_floating.cleared == 0);
    PURR_CHECK(flat.slidOnNothing + solid.slidOnNothing + flat_floating.slidOnNothing + solid_floating.slidOnNothing == 0);
    purr_world_free(&w);
}

// Quaternion.get_euler of Godot 4.7.2: any, near straight up and down and there, and about x alone past it
static const struct {
    purr_float4 turn;
    float x, y, z;
} turns[] = {
    {{0.038100891f, 0.281700194f, -0.407128543f, 0.868009031f}, 0.300000f, 0.500000f, -0.800000f},
    {{0.370242268f, 0.734055698f, 0.529847741f, -0.208192796f}, -1.200000f, 2.900000f, 1.100000f},
    {{0.697416782f, -0.104597136f, 0.106739432f, 0.700910866f}, 1.564998f, 0.400007f, 0.700010f},
    {{0.698323250f, -0.105151862f, 0.106185377f, 0.700008929f}, 1.568013f, 0.400008f, 0.700004f},
    {{-0.601847768f, 0.369447589f, 0.369743079f, 0.603802860f}, -1.568034f, 0.400002f, 0.700028f},
    {{0.699166715f, -0.105668694f, 0.105668738f, 0.699166775f}, 1.570796f, -0.300000f, 0.000000f},
    {{-0.602825820f, 0.369595677f, 0.369595706f, 0.602825880f}, -1.570796f, 1.100000f, 0.000000f},
    {{0.766044438f, 0.000000000f, 0.000000000f, 0.642787635f}, 1.745329f, 0.000000f, 0.000000f},
    {{-0.948984623f, 0.000000000f, 0.000000000f, 0.315322369f}, -2.500000f, 0.000000f, 0.000000f},
    {{0.000000000f, 0.997494996f, 0.000000000f, 0.070737198f}, -0.000000f, 3.000000f, 0.000000f},
    {{0.000000000f, 0.000000000f, 0.997494996f, 0.070737198f}, -0.000000f, 0.000000f, 3.000000f},
};

PURR_TEST(godot_a_turns_angles_are_godots)
{
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < (int)(sizeof turns / sizeof turns[0]); i++) {
        w.Asked.turn.value = turns[i].turn;
        purr_world_tick(&w);
        const purr_float3 a = w.Asked.angles;
        const bool right = near(a.x, turns[i].x) && near(a.y, turns[i].y) && near(a.z, turns[i].z);
        if (!right) printf("    turn %d is %g, %g, %g, and Godot's %g, %g, %g\n", i, (double)a.x, (double)a.y, (double)a.z,
                           (double)turns[i].x, (double)turns[i].y, (double)turns[i].z);
        PURR_CHECK(right);
    }
    // Between the two poles (its sine is 0.0000009 from 1): the engine still tells y from z here, and GodotSharp, whose
    // pole is a millionth, gives (1.5707964, -0.3000004, 0)
    w.Asked.turn.value = (purr_float4){0.6987621f, -0.10542074f, 0.105916664f, 0.69957095f};
    purr_world_tick(&w);
    PURR_CHECK(near(w.Asked.angles.z, 0.7f) && near(w.Asked.angles2.y, -0.3f) && w.Asked.angles2.z == 0.0f);
    w.Asked.turn.value = turns[3].turn; // 1.568: both tell them
    purr_world_tick(&w);
    PURR_CHECK(near(w.Asked.angles.z, 0.7f) && near(w.Asked.angles2.z, 0.7f));
    purr_world_free(&w);
}

// global_rotation of a Node3D under a parent that is turned by (0.3, 0.7, -0.4) and scaled, in Godot 4.7.2. Under each parent:
// what one is turned by for a global_rotation of (0.9, -0.5, 1.1), and by look_at. And the global_rotation of one turned by
// (0.2, 0.4, 0.6) at three scales of its own
static const struct {
    const char *said;
    float above[3][3]; // Its global_basis
    struct { float turn[4], local[4]; } set[2];
    struct { float scale[3], turn[4]; } read[3];
} parents[] = {
    {"twice as large", {{1.260658f, -0.744051f, -1.362765f}, {0.946389f, 1.759846f, -0.085372f}, {1.230889f, -0.59104f, 1.461363f}},
     {{{0.24285f, -0.410204f, 0.547763f, 0.687541f}, {0.069319f, -0.5214f, 0.770732f, 0.359596f}},
      {{0.012113f, -0.741748f, 0.670436f, 0.013401f}, {-0.057389f, -0.622573f, 0.663074f, -0.411632f}}},
     {{{1.0f, 1.0f, 1.0f}, {0.337069f, 0.427057f, -0.021203f, 0.838783f}}, {{-1.0f, 1.0f, 1.0f}, {-0.838783f, 0.021203f, 0.427057f, 0.337069f}}, {{1.0f, 1.5f, 1.0f}, {0.337069f, 0.427057f, -0.021203f, 0.838783f}}}},
    {"flipped along x", {{-0.630329f, 0.372026f, 0.681383f}, {0.473195f, 0.879923f, -0.042686f}, {0.615445f, -0.29552f, 0.730682f}},
     {{{0.24285f, -0.410204f, 0.547763f, 0.687541f}, {-0.359596f, 0.770732f, 0.5214f, 0.069319f}},
      {{0.327653f, -0.381576f, 0.146783f, 0.851762f}, {0.617812f, -0.476883f, -0.56303f, -0.271825f}}},
     {{{1.0f, 1.0f, 1.0f}, {0.827587f, -0.528357f, -0.176948f, -0.068036f}}, {{-1.0f, 1.0f, 1.0f}, {0.068036f, 0.176948f, -0.528357f, 0.827587f}}, {{1.0f, 1.5f, 1.0f}, {0.827587f, -0.528357f, -0.176948f, -0.068036f}}}},
    {"flipped along x and y", {{-0.630329f, 0.372026f, 0.681383f}, {-0.473195f, -0.879923f, 0.042686f}, {0.615445f, -0.29552f, 0.730682f}},
     {{{0.24285f, -0.410204f, 0.547763f, 0.687541f}, {-0.5214f, -0.069319f, -0.359596f, 0.770732f}},
      {{-0.479364f, 0.245817f, 0.141894f, 0.830452f}, {0.18041f, -0.598618f, 0.769081f, -0.132753f}}},
     {{{1.0f, 1.0f, 1.0f}, {-0.210448f, -0.011462f, -0.975324f, 0.065751f}}, {{-1.0f, 1.0f, 1.0f}, {0.065751f, -0.975324f, 0.011462f, 0.210448f}}, {{1.0f, 1.5f, 1.0f}, {-0.210448f, -0.011462f, -0.975324f, 0.065751f}}}},
    {"scaled (3, 1, 0.5)", {{1.890987f, -1.116077f, -2.044147f}, {0.473195f, 0.879923f, -0.042686f}, {0.307722f, -0.14776f, 0.365341f}},
     {{{0.24285f, -0.410204f, 0.547763f, 0.687541f}, {0.106966f, -0.628514f, 0.464075f, 0.61495f}},
      {{0.125621f, 0.85436f, -0.441942f, 0.24285f}, {0.003638f, 0.702288f, -0.150827f, 0.695722f}}},
     {{{1.0f, 1.0f, 1.0f}, {0.168759f, 0.361573f, -0.151871f, 0.904279f}}, {{-1.0f, 1.0f, 1.0f}, {0.904279f, -0.151871f, -0.361573f, -0.168759f}}, {{1.0f, 1.5f, 1.0f}, {0.168759f, 0.361573f, -0.151871f, 0.904279f}}}},
    {"scaled (3, 1, -0.5)", {{1.890987f, -1.116077f, -2.044147f}, {0.473195f, 0.879923f, -0.042686f}, {-0.307722f, 0.14776f, -0.365341f}},
     {{{0.24285f, -0.410204f, 0.547763f, 0.687541f}, {0.628514f, 0.106965f, 0.614949f, -0.464075f}},
      {{0.07551f, 0.88913f, -0.422484f, 0.158913f}, {0.71172f, 0.015253f, -0.682152f, -0.167004f}}},
     {{{1.0f, 1.0f, 1.0f}, {0.33722f, -0.050456f, 0.93314f, 0.11396f}}, {{-1.0f, 1.0f, 1.0f}, {-0.11396f, -0.93314f, -0.050456f, 0.33722f}}, {{1.0f, 1.5f, 1.0f}, {0.33722f, -0.050456f, 0.93314f, 0.11396f}}}},
};

static bool same_turn(const purr_float4 q, const float e[4])
{
    return fabsf(fabsf(q.x * e[0] + q.y * e[1] + q.z * e[2] + q.w * e[3]) - 1.0f) < 1e-5f;
}

PURR_TEST(godot_a_turn_under_a_scaled_parent_is_godots)
{
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < (int)(sizeof parents / sizeof parents[0]); i++) {
        const float(*c)[3] = parents[i].above;
        w.Asked.above = (purr_float4x4){{c[0][0], c[0][1], c[0][2], 0}, {c[1][0], c[1][1], c[1][2], 0}, {c[2][0], c[2][1], c[2][2], 0}, {1, 2, 3, 1}};
        for (int k = 0; k < 2; k++) {
            const float *q = parents[i].set[k].turn;
            w.Asked.turn.value = (purr_float4){q[0], q[1], q[2], q[3]};
            purr_world_tick(&w);
            const bool right = same_turn(w.Asked.under.value, parents[i].set[k].local);
            if (!right) printf("    turned to the world's %s, under one %s, isn't as Godot has it\n", k ? "look_at" : "global_rotation", parents[i].said);
            PURR_CHECK(right);
        }
        for (int k = 0; k < 3; k++) {
            const float *s = parents[i].read[k].scale;
            w.Asked.own.value = (purr_float4){0.151891f, 0.159933f, 0.269235f, 0.937477f};
            w.Asked.scale = (purr_float3){s[0], s[1], s[2]};
            purr_world_tick(&w);
            const bool right = same_turn(w.Asked.facing.value, parents[i].read[k].turn);
            if (!right) printf("    the global_rotation of one scaled (%g, %g, %g), under one %s, isn't Godot's\n", (double)s[0], (double)s[1], (double)s[2], parents[i].said);
            PURR_CHECK(right);
        }
    }
    purr_world_free(&w);
}

PURR_TEST(godot_layers_and_masks_meet_as_godots_do)
{
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    printf("    %d pairs, %d wrong; %d queries wrong\n", w.Layered.pairs, w.Layered.wrong, w.Layered.misses);
    PURR_CHECK(w.Layered.pairs == 42 * 42 * 3 && w.Layered.wrong == 0 && w.Layered.misses == 0);
    for (int i = 0; i < 100; i++) purr_world_tick(&w);
    PURR_CHECK(w.Layered.stood && w.Layered.ghostFound);
    PURR_CHECK(purr_get_Box3D_Body(&w, w.Layered.loner).position.y < 1.5f); // Past the ledge, whose own mask holds nothing up
    PURR_CHECK(purr_get_Box3D_Body(&w, w.Layered.diver).position.y < -2.0f); // Through the floor once code changed its layer and mask
    const float landed = purr_get_Box3D_Body(&w, w.Layered.lander).position.y; // On the shelf, whose top is at 2.5
    if (fabsf(landed - 2.75f) > 0.05f) printf("    the body that meets layer 32 alone is at %g\n", (double)landed);
    PURR_CHECK(fabsf(landed - 2.75f) <= 0.05f);
    const Godot_Layers layers = purr_get_Godot_Layers(&w, w.Layered.diver);
    PURR_CHECK(layers.layer == 2 && layers.mask == 0);
    PURR_CHECK(purr_get_Godot_Character3D(&w, w.Layered.guard).meets == 6);
    const Box3D_Wheel wheel = purr_get_Box3D_Wheel(&w, w.Layered.wheel);
    PURR_CHECK(wheel.mask == 6 && wheel.category == -1);
    purr_world_free(&w);
}

// Godot 4.7.2 with Jolt, asked of the same walls: each shape a slide touches where it stopped, that the move goes into (a
// flat one by up to four points there, and once here); move_and_collide keeps one contact unless told how many
PURR_TEST(godot_a_slide_lists_every_shape_it_touches)
{
    enum { FLOOR = 1, SIDE_BY_SIDE = 2 | 4, CORNER = 8 | 16 };
    // A box, then a capsule (the third box's floor is past the six points Godot keeps, which are its walls')
    static const int godots[] = {SIDE_BY_SIDE, CORNER, SIDE_BY_SIDE | FLOOR, SIDE_BY_SIDE, CORNER, SIDE_BY_SIDE | FLOOR};
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 14; i++) purr_world_tick(&w);
    PURR_REQUIRE(purr_list_count(w.Pushed.touched) == 6);
    for (int i = 0; i < 6; i++) {
        const int touched = *(const int32_t *)purr_list_at(w.Pushed.touched, i, sizeof(int32_t));
        const int count = *(const int32_t *)purr_list_at(w.Pushed.count, i, sizeof(int32_t));
        const int apart = *(const int32_t *)purr_list_at(w.Pushed.apart, i, sizeof(int32_t));
        const int alone = *(const int32_t *)purr_list_at(w.Pushed.alone, i, sizeof(int32_t));
        const int four = *(const int32_t *)purr_list_at(w.Pushed.four, i, sizeof(int32_t));
        printf("    pusher %d: %d contacts of %x, Godot's %x; %d not where they touch; move_and_collide keeps %d, and %d\n", i, count, (unsigned)touched,
               (unsigned)godots[i], apart, alone, four);
        PURR_CHECK(touched == godots[i]);
        PURR_CHECK(apart == 0 && alone == 1 && four == count);
    }
    purr_world_free(&w);
}

// One that starts in a wall walks away from it, and along it, as fast as it says: which way it walks isn't the way in
PURR_TEST(godot_a_character_in_a_wall_walks_out_of_it)
{
    static const char *const ways[] = {"move_and_slide", "floating", "move_and_collide"}, *const shapes[] = {"box", "sphere", "capsule"};
    static const char *const starts[] = {"4 mm in", "20 mm in", "after a graze"};
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 66; i++) purr_world_tick(&w);
    PURR_REQUIRE(purr_list_count(w.Left.gone) == 54);
    for (int i = 0; i < 54; i++) {
        const purr_float3 gone = *(const purr_float3 *)purr_list_at(w.Left.gone, i, sizeof(purr_float3));
        const bool along = i % 6 >= 3;
        const float far = along ? gone.z : gone.x, aside = along ? gone.x : 0.0f;
        const bool right = far > 3.95f && far < 4.1f && aside > -0.001f && aside < 0.04f;
        if (!right) printf("    %s, a %s %s, %s it: went %g m of 4, and %g aside\n", ways[i / 18], shapes[i / 6 % 3], starts[i % 3],
                           along ? "along" : "away from", (double)far, (double)aside);
        PURR_CHECK(right);
    }
    purr_world_free(&w);
}

PURR_TEST(godot_characters_that_wander_a_minute_go_through_no_wall)
{
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 3600; i++) purr_world_tick(&w);
    if (w.Room.gone) printf("    one was in a wall or through it %d times\n", w.Room.gone);
    PURR_CHECK(w.Room.gone == 0);
    purr_world_free(&w);
}

PURR_TEST(godot_and_godotsharp_differ_where_they_do)
{
    purr_world_init(&w, 1.0f / 60.0f);
    w.Asked.x = -2.5f;
    w.Asked.y = 2.0f;
    w.Asked.z = 5.0f;
    w.Asked.v = (purr_float2){-2.5f, 0.0f};
    purr_world_tick(&w);
    PURR_CHECK(w.Asked.round.x == -3.0f && w.Asked.round.y == -0.5f && w.Asked.round.z == 1.5f && w.Asked.round.w == 3.5f);
    PURR_CHECK(w.Asked.snapped.x == -2.0f && w.Asked.snapped.y == -2.0f && w.Asked.snapped.z == -2.0f && w.Asked.snapped.w == 3.5f);
    w.Asked.x = 0.000005f;
    w.Asked.y = 1.0f;
    w.Asked.z = 1.000005f;
    purr_world_tick(&w);
    PURR_CHECK(w.Asked.zero && !w.Asked.zeroSharp && w.Asked.equal && !w.Asked.equalSharp);
    purr_world_free(&w);
}
