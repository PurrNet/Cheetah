#include <string.h>

#include "game.h"
#include "purr_test.h"

// world_points.purr: where an entity is, asked for alone, has the bits of its matrix's last column.
// world_points_codegen.cmake checks that no matrix is made for it

static purr_world world;

static bool same_bits(purr_float3 a, purr_float3 b)
{
    return memcmp(&a, &b, sizeof a) == 0;
}

PURR_TEST(a_place_has_the_bits_of_the_matrix)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int tick = 0; tick < 6; tick++) {
        purr_world_tick(&world);
        PURR_CHECK(world.Tree.asked == tick + 1);
        for (int i = 0; i < 8; i++) {
            const Point point = purr_get_Point(&world, world.Tree.all.at[i]);
            PURR_CHECK(point.id == i);
            PURR_CHECK(same_bits(point.at, point.matrix));
        }
        const Held held = purr_get_Held(&world, world.Tree.all.at[7]);
        PURR_CHECK(same_bits(held.at, held.matrix));
        PURR_CHECK(same_bits(held.other, held.otherMatrix));
    }
    // One under nothing is its localPosition as it stands, a minus zero with it, and one with no Transform is nowhere
    const Point root = purr_get_Point(&world, world.Tree.all.at[0]);
    PURR_CHECK(same_bits(root.at, purr_f3(3.3f, -0.0f, 7.1f)));
    PURR_CHECK(same_bits(purr_get_Point(&world, world.Tree.all.at[5]).at, purr_f3(0, 0, 0)));
    // ...and one under others is where they put it
    PURR_CHECK(!same_bits(purr_get_Point(&world, world.Tree.all.at[1]).at, purr_f3(1.7f, 2.3f, -4.9f)));
    PURR_CHECK(same_bits(purr_get_Point(&world, world.Tree.all.at[3]).at, root.at));
    // Its own Transform is read as the system has changed it, before the world has it
    const Held held = purr_get_Held(&world, world.Tree.all.at[7]);
    PURR_CHECK(held.at.x > 1.55f && held.at.x < 1.65f);
    PURR_CHECK(held.other.x > -5.1f && held.other.x < -5.0f);
    purr_world_free(&world);
}

PURR_TEST(a_place_in_the_local_world_has_the_bits_of_its_matrix)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local local = {0};
    purr_views views = {0};
    purr_local_init(&local);
    for (int i = 0; i < 3; i++) {
        purr_world_tick(&world);
        purr_frame(&world, NULL, 1.0f, &world, NULL, 1, &local, &views);
    }
    const Beside *beside = &local.Beside;
    PURR_CHECK(beside->ready);
    PURR_CHECK(same_bits(beside->at, purr_f3(20.5f, -0.0f, 3)) && same_bits(beside->at, beside->matrix));
    PURR_CHECK(!same_bits(beside->childAt, purr_f3(4, 5, 6)) && same_bits(beside->childAt, beside->childMatrix));
    purr_local_free(&local);
    purr_world_free(&world);
}
