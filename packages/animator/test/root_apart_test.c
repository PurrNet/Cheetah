// Root motion of animators under what is scaled and flipped (root_apart.purr). Unity turns it by the object's localRotation
// and then by its parent's rotation in the world, and sizes it by the object's localScale and its parent's lossyScale, so
// under a flipped parent it goes neither where the object's axes point nor as the object is turned. The numbers are its own,
// measured in 6000.0. What it does under two of them is in tests/engine_against_match (game/root/under_two and the like).

#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "root_apart.h"
#include "purr/pack.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world w;

// Animator.deltaPosition of a step of (0.05, 0.025, 0.2), of an object turned by (10, 20, 30) under one turned by (10, 40, -20)
static const struct {
    const char *said;
    float moved[3];
} unity[] = {
    {"not scaled", {0.186965f, -0.054628f, 0.072006f}},
    {"under one flipped along x", {0.124986f, -0.075512f, 0.147653f}},
    {"under one flipped along x and y", {0.113716f, -0.11931f, 0.126329f}},
    {"under one scaled (3, 1, -0.5)", {0.023433f, 0.096709f, -0.152392f}},
    {"itself flipped along x", {0.124986f, -0.075512f, 0.147653f}},
    {"under one scaled (2, -1, 1), itself (1, 1, -1.5)", {-0.169167f, 0.129438f, -0.23506f}},
};
enum { KINDS = sizeof unity / sizeof unity[0] };
enum { NOTHING, KINEMATIC, DYNAMIC, COLLIDER, CHARACTER, TURNS, TURNS_KINEMATIC, HAS };
static const char *const with[HAS] = {"no body", "a kinematic body", "a dynamic body", "a collider", "a character", "no body, turning", "a kinematic body, turning"};

// Quaternion.Euler(10, 40, -20) * Quaternion.Euler(10, 20, 30)
static const purr_quaternion plain = {{0.2489968f, 0.4359843f, -0.0047877f, 0.8648094f}};

static purr_entity of(int kind, int has)
{
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (!purr_entity_alive(&w.entities, e) || !purr_has_Case(&w, e)) continue;
        const Case c = purr_get_Case(&w, e);
        if (c.kind == kind && c.has == has) return e;
    }
    return (purr_entity){0};
}

static bool near(const int kind, const int has, const char *what, const purr_float3 v, const float x, const float y, const float z)
{
    if (fabsf(v.x - x) < 1e-4f && fabsf(v.y - y) < 1e-4f && fabsf(v.z - z) < 1e-4f) return true;
    printf("    %s, with %s: %s is (%g, %g, %g), wanted (%g, %g, %g)\n", unity[kind].said, with[has], what, (double)v.x, (double)v.y, (double)v.z,
           (double)x, (double)y, (double)z);
    return false;
}

static bool same_turn(const purr_quaternion a, const purr_quaternion b)
{
    return fabsf(fabsf(a.value.x * b.value.x + a.value.y * b.value.y + a.value.z * b.value.z + a.value.w * b.value.w) - 1.0f) < 1e-5f;
}

static void start(void)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&w, 1.0f / 16.0f);
    purr_world_tick(&w);
}

PURR_TEST(root_motion_under_a_flipped_object_goes_where_unitys_does)
{
    start();
    for (int kind = 0; kind < (int)KINDS; kind++) {
        const float *m = unity[kind].moved;
        PURR_CHECK(near(kind, NOTHING, "how far a step takes it", purr_get_Case(&w, of(kind, NOTHING)).told, m[0], m[1], m[2]));
    }
    // ...and each is taken there, whatever it has
    for (int tick = 0; tick < 8; tick++) {
        purr_world_tick(&w);
        for (int kind = 0; kind < (int)KINDS; kind++) {
            for (int has = 0; has < HAS; has++) {
                if (has == TURNS) continue; // (what it goes by turned with it by then)
                const Case c = purr_get_Case(&w, of(kind, has));
                PURR_CHECK(hypotf(hypotf(c.due.x, c.due.y), c.due.z) > 0.02f);
                PURR_CHECK(near(kind, has, "how far it went", (purr_float3){c.at.x - c.from.x, c.at.y - c.from.y, c.at.z - c.from.z}, c.due.x, c.due.y, c.due.z));
            }
        }
    }
}

// It turns about its object's own axes; a body goes to how the localRotations have it, which isn't how it's turned under
// one that's flipped
PURR_TEST(root_motion_turns_a_flipped_object_as_unitys_does)
{
    start();
    for (int kind = 0; kind < (int)KINDS; kind++) {
        const purr_quaternion was = purr_get_Transform(&w, of(kind, TURNS)).localRotation;
        purr_world_tick(&w);
        const purr_quaternion by = purr_get_Animator_Animated(&w, of(kind, TURNS)).rootRotation;
        PURR_CHECK(fabsf(by.value.y) > 0.01f);
        PURR_CHECK(same_turn(purr_get_Transform(&w, of(kind, TURNS)).localRotation, purr_mul_q(was, by)));
    }
    purr_world_free(&w);
    purr_world_init(&w, 1.0f / 16.0f);
    purr_world_tick(&w);
    for (int kind = 0; kind < (int)KINDS; kind++) {
        const purr_quaternion by = purr_get_Animator_Animated(&w, of(kind, TURNS_KINEMATIC)).rootRotation;
        PURR_CHECK(same_turn(purr_get_Box3D_Body(&w, of(kind, TURNS_KINEMATIC)).rotation, purr_mul_q(plain, by)));
    }
    purr_world_free(&w);
}
