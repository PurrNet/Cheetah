// `public PurrRigidbody puckPrefab;` and `puck = Instantiate(puckPrefab, ...)`: prefabs held by a body, a collider or an
// agent of their roots', in a game written in Unity's C# (compiler/csharp/tests/identity-part-prefabs, whose lowered Purr
// this is). Gravity pulls the prefab, so one that is held still was held by the code. 50 ticks a second.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world w;

static bool near3(const char *what, const purr_float3 v, const float x, const float y, const float z)
{
    if (fabsf(v.x - x) < 1e-3f && fabsf(v.y - y) < 1e-3f && fabsf(v.z - z) < 1e-3f) return true;
    printf("    %s is (%g, %g, %g), not (%g, %g, %g)\n", what, v.x, v.y, v.z, x, y, z);
    return false;
}
#define IS(v, ...) near3(#v, v, __VA_ARGS__)

static Rink rink(void)
{
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (purr_has_Rink(&w, e)) return purr_get_Rink(&w, e);
    }
    return (Rink){0};
}

PURR_TEST(in_unity_a_prefab_held_by_its_rigidbody_gives_the_new_objects)
{
    purr_world_init(&w, 1.0f / 50.0f);
    for (int i = 0; i < 4 && rink().ticks != 1; i++) purr_world_tick(&w);
    Rink r = rink();
    PURR_REQUIRE(r.ticks == 1);

    PURR_REQUIRE(purr_has_Box3D_Body(&w, r.puck) && purr_has_Box3D_Body(&w, r.shot) && purr_has_Box2D_Body(&w, r.disc));
    PURR_CHECK(purr_has_Puck(&w, r.puck) && purr_get_Box3D_Body(&w, r.puck).type == Box3D_BodyType_Kinematic);
    PURR_CHECK(purr_entity_equal(r.whole, r.shot) && purr_get_Puck(&w, r.shot).health == 50 && IS(r.starts, 0, 10, 0));
    // From the array in its order, and then the one the `?:` picks
    PURR_REQUIRE(purr_list_count(r.thrown) == 3);
    purr_entity thrown[3];
    for (int i = 0; i < 3; i++) thrown[i] = *(const purr_entity *)purr_list_at(r.thrown, i, sizeof(purr_entity));
    PURR_CHECK(purr_get_Puck(&w, thrown[0]).health == 20 && purr_get_Box3D_Body(&w, thrown[0]).mass == 5);
    PURR_CHECK(purr_get_Puck(&w, thrown[1]).health == 10 && purr_get_Box3D_Body(&w, thrown[1]).velocity.z == 1);
    PURR_CHECK(purr_get_Box3D_Body(&w, thrown[2]).velocity.z == 10);
    // The one set on the line that makes it
    int heavy = 0;
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        heavy += purr_has_Box3D_Body(&w, e) && purr_get_Box3D_Body(&w, e).mass == 7;
    }
    PURR_CHECK(heavy == 1);
    PURR_REQUIRE(purr_has_Navigation_Agent(&w, r.wolf));
    PURR_CHECK(purr_get_Navigation_Agent(&w, r.wolf).speed == 6);
    PURR_CHECK(purr_has_Box3D_Box(&w, r.crate) && IS(r.crateAt, 0, 0, 20));

    const purr_entity shot = r.shot, disc = r.disc;
    const purr_float3 shot_from = purr_get_Box3D_Body(&w, shot).position;
    const float disc_from = purr_get_Box2D_Body(&w, disc).position.x;
    for (int i = 0; i < 50; i++) purr_world_tick(&w);
    r = rink();
    PURR_CHECK(IS(purr_get_Box3D_Body(&w, r.puck).position, 1, 2, 3));
    PURR_CHECK(IS(purr_get_Box3D_Body(&w, shot).position, shot_from.x + 3, shot_from.y + 1, shot_from.z));
    PURR_CHECK(fabsf(purr_get_Box2D_Body(&w, disc).position.x - disc_from - 1) < 1e-3f);
    purr_world_free(&w);
}
