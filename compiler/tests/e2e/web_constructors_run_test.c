// What a web game's simulated classes are made by: their constructors and the starts of their fields that are worked out
// (web/tests/lower/constructors, whose lowered Purr this is), run with the Box3D package

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool near(const float x, const float y)
{
    return fabsf(x - y) < 0.01f;
}

static bool at(const purr_float3 place, const float x, const float y, const float z)
{
    return near(place.x, x) && near(place.y, y) && near(place.z, z);
}

static purr_float3 place_of(const purr_entity e)
{
    return purr_get_Transform(&world, e).localPosition;
}

PURR_TEST(web_constructors_run_make_each_object_whole)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    purr_world_player_joined(&world, purr_player_from_index(0));
    for (int i = 0; i < 61; i++) purr_world_tick(&world);

    Maker maker = {0};
    Hull hulls[2] = {{0}};
    Engine engines[2] = {{0}};
    int ships = 0, scouts = 0, owned = 0, bare = 0;
    float ship_z = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Maker(&world, e)) maker = purr_get_Maker(&world, e);
        scouts += purr_has_Scout(&world, e);
        if (purr_has_Flag(&world, e) && purr_has_Owner(&world, e)) {
            owned++;
            PURR_CHECK(at(place_of(e), 0, 0, 60) && purr_player_index(purr_get_Owner(&world, e).player) == 0);
        }
        if (!purr_has_Ship(&world, e)) continue;
        const int which = purr_get_Hull(&world, e).size == 7 ? 0 : 1; // The first was given that
        ships++;
        hulls[which] = purr_get_Hull(&world, e);
        engines[which] = purr_get_Engine(&world, e);
        bare += purr_get_Bare(&world, e).n;
        const purr_float3 place = purr_get_Box3D_Body(&world, e).position;
        PURR_CHECK(near(place.y, which == 0 ? 50.0f : 0.0f));
        if (which == 0) ship_z = place.z;
    }
    const Unit unit = purr_get_Unit(&world, maker.unit), elite = purr_get_Unit(&world, maker.made), scout = purr_get_Unit(&world, maker.scout);
    printf("    unit %d of %d, began %d at %.6g, %d changes; read %d; elite %d of %d, rank %d; hull %d\n", unit.hp, unit.most, unit.began, (double)unit.beganAt.y, unit.changes,
           maker.read, elite.hp, elite.most, purr_get_Elite(&world, maker.made).rank, maker.hull);

    // Its own starts first, in the order they're written, then the body: `most` is of the 10 it starts with, and not of the 11
    PURR_CHECK(maker.read == 11 && unit.most == 20 && near(unit.speed, 2.5f));
    // An event of it is after all that, and after what the code that made it did in the tick
    PURR_CHECK(unit.hp == 30 && unit.began == 30 && at(unit.beganAt, 1, 2, 3) && unit.changes == 0);
    // The class above it is whole before its own starts, and its body is last
    const Elite rank = purr_get_Elite(&world, maker.made);
    PURR_CHECK(elite.hp == 15 && elite.most == 20 && near(elite.speed, 9) && rank.rank == 21 && purr_entity_equal(rank.lead, maker.unit));
    PURR_CHECK(scout.hp == 30 && scouts == 2);
    // Where each puts itself: the one a spawn gives a place has that, and one under another is that far from it
    PURR_CHECK(purr_list_count(maker.flags) == 4 && owned == 1);
    const purr_float3 places[4] = {{4, 0, 0}, {8, 0, 0}, {9, 9, 9}, {4, 0, 0}};
    for (int i = 0; i < 4; i++) {
        const purr_entity *const flag = purr_list_read(&world.heap, maker.flags, i, sizeof *flag);
        PURR_CHECK(at(place_of(*flag), places[i].x, places[i].y, places[i].z));
    }
    // Each class of a defined entity runs its own, and what the spawn gives comes after: `twice` is of the 6 it was made with
    PURR_CHECK(ships == 2 && maker.hull == 712 && hulls[0].twice == 12 && hulls[1].size == 6 && hulls[1].twice == 12);
    PURR_CHECK(near(engines[0].power, 3) && engines[0].kept == 8 && near(engines[1].power, 3) && engines[1].kept == 2 && bare == 10);
    PURR_CHECK(ship_z > 0.9f && ship_z < 1.1f); // Its body, which the code that made it pushed
    purr_world_free(&world);
}
