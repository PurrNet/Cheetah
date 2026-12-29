// What a method does with an entity it has just spawned, in a web game's simulated TypeScript (web/tests/lower/made, whose
// lowered Purr this is), run with the Box3D package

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

PURR_TEST(web_made_run_reads_and_changes_what_it_spawned)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 61; i++) purr_world_tick(&world);
    Thrower t = {0};
    PuckState pucks[6] = {{0}};
    Box3D_Body bodies[6] = {{0}};
    float torque = 0;
    int marks = 0, last = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Thrower(&world, e)) t = purr_get_Thrower(&world, e);
        if (purr_has_Box3D_Wheel(&world, e)) torque = purr_get_Box3D_Wheel(&world, e).motorTorque;
        marks += purr_has_Mark(&world, e);
        last += purr_has_Mark(&world, e) && purr_get_Mark(&world, e).hp == 90;
        if (!purr_has_PuckState(&world, e)) continue;
        const PuckState p = purr_get_PuckState(&world, e);
        PURR_CHECK(p.number >= 1 && p.number <= 5);
        pucks[p.number] = p;
        bodies[p.number] = purr_get_Box3D_Body(&world, e);
    }
    printf("    seen %d at %.6g a second, put at %.6g, torque %.6g and %.6g; began at %.6g with %d hits; a second on at %.6g; hits %d %d, later %d\n", t.seen, (double)t.speed,
           (double)t.place.y, (double)t.torque, (double)torque, (double)pucks[1].began.x, pucks[1].hitsThen, (double)bodies[1].position.x, pucks[2].hits, pucks[4].hits, t.later);
    // Read back where it's set, there as the entity begins, and moved by it from the next step on
    PURR_CHECK(t.seen == 2 && near(t.speed, 3) && at(pucks[1].began, 3, 0, 0) && pucks[1].hitsThen == 2 && pucks[1].hits == 2);
    PURR_CHECK(bodies[1].position.x > 2.9f && bodies[1].position.x < 3.1f && purr_get_PuckState(&world, t.puck).number == 1);
    // By a method it's handed to, stood elsewhere, and kinematic, which nothing pushes: it goes by its own velocity
    PURR_CHECK(at(t.place, 0, 20, 0) && pucks[2].hits == 100 && bodies[2].type == Box3D_BodyType_Kinematic && near(bodies[2].position.y, 20));
    PURR_CHECK(near(t.torque, 25) && near(torque, 25)); // A wheel it's spawned with
    PURR_CHECK(marks == 10 && last == 1 && purr_get_Mark(&world, t.mark).hp == 13 && purr_get_Mark(&world, purr_get_Mark(&world, t.mark).next).hp == 50);
    PURR_CHECK(at(purr_get_Transform(&world, t.mark).localPosition, 7, 0, 0));
    // By its own methods: 1 and then 2 hits, both there as it begins, and one spawned by the method of another as new
    PURR_CHECK(pucks[5].hits == 3 && pucks[5].hitsThen == 3 && t.struck == 91);
    const Mark grown = purr_get_Mark(&world, t.grown);
    PURR_CHECK(grown.hp == 75 && purr_get_Mark(&world, grown.next).hp == 72 && at(purr_get_Transform(&world, grown.next).localPosition, 1, 0, 0));
    PURR_CHECK(at(purr_get_Transform(&world, t.grown).localPosition, 1, 0, 0));
    PURR_CHECK(pucks[4].hitsThen == 5 && pucks[4].hits == 6 && t.later == 6); // Its own method, after a wait
    purr_world_free(&world);
}
