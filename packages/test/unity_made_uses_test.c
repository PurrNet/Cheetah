// An object the code has just spawned, read and called on the lines after its Instantiate, in a game written in Unity's
// C# (compiler/csharp/tests/identity-made-uses, whose lowered Purr this is). 50 ticks a second.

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

static Maker maker(void)
{
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (purr_has_Maker(&w, e)) return purr_get_Maker(&w, e);
    }
    return (Maker){0};
}

static int guns(void)
{
    int count = 0;
    for (uint32_t i = 0; i < w.entities.next_unused; i++) count += purr_has_Gun(&w, purr_entity_in_slot(&w.entities, i));
    return count;
}

PURR_TEST(in_unity_a_new_object_is_read_and_called_right_after_its_instantiate)
{
    purr_world_init(&w, 1.0f / 50.0f);
    for (int i = 0; i < 4 && maker().ticks != 1; i++) purr_world_tick(&w);
    Maker m = maker();
    PURR_REQUIRE(m.ticks == 1);

    // Its fields as the prefab has them, then as each line left them, through a method, a child's and an interface
    PURR_CHECK(m.began == 10 && m.left == 13 && m.heat == 3 && m.rounds == 14);
    PURR_CHECK(m.chained == 6 && m.once == 10);
    PURR_REQUIRE(purr_has_Gun(&w, m.gun));
    const Gun gun = purr_get_Gun(&w, m.gun);
    PURR_CHECK(gun.ammo == 14 && purr_get_Barrel(&w, gun.barrel).heat == 6);
    // Its own OnEarlySpawned, and its child's, ran after all of that
    PURR_CHECK(gun.woke == 14 && purr_get_Barrel(&w, gun.barrel).woke == 6);

    PURR_REQUIRE(purr_has_Gun(&w, m.tested));
    PURR_CHECK(purr_get_Gun(&w, m.tested).spare == 3 && purr_get_Gun(&w, m.tested).ammo == 7 && m.fromParts == 73);

    // Its place, a child's, its body and who made it, from its own methods
    PURR_REQUIRE(purr_has_Gun(&w, m.placed) && !purr_entity_is_null(m.shell));
    PURR_CHECK(IS(m.muzzleAt, 1, 7, 2) && m.drop == 12 && m.kicked == 1);
    PURR_CHECK(IS(purr_get_Box3D_Body(&w, m.placed).velocity, 0, 1, 0) && IS(purr_get_Box3D_Body(&w, m.placed).position, 1, 7, 0));

    PURR_CHECK(m.heard == 3 && purr_has_Gun(&w, m.listened));
    PURR_CHECK(m.asInterface == 17 && m.isLoaded && m.found == 21);
    PURR_CHECK(guns() == 8); // (and none of the one scrapped as it was made)
    // A body its Awake keeps in a field is the object's own from the start
    PURR_REQUIRE(purr_has_Bullet(&w, m.bullet));
    PURR_CHECK(IS(purr_get_Box3D_Body(&w, m.bullet).velocity, 0, 0, 1) && purr_get_Bullet(&w, m.bullet).health == 5);

    // A coroutine a method of its started goes on with it
    for (int i = 0; i < 3; i++) purr_world_tick(&w);
    m = maker();
    PURR_CHECK(purr_get_Gun(&w, m.reloading).reloaded == 17);
    purr_world_free(&w);
}
