// Unity's NavMeshObstacle in a game written in C# (compiler/csharp/tests/identity-obstacle, whose lowered Purr this is), run
// with the Navigation package at 50 ticks a second: two rooms, a door in the doorway between them, a crate behind it and a
// guard who goes through; one with Auto Repath off; and what code reads and sets of an obstacle, gives an object, and turns
// on where someone died.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

#define FIND(type)                                                         \
    static purr_entity find_##type(void)                                   \
    {                                                                      \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {        \
            const purr_entity e = purr_entity_in_slot(&world.entities, i); \
            if (purr_has_##type(&world, e)) return e;                      \
        }                                                                  \
        return (purr_entity){0};                                           \
    }
FIND(Crate)
FIND(Door)
FIND(Guard)
FIND(Keeper)
FIND(Yard)

// Changes a component of an entity's, `as` being it
#define CHANGE(type, e, ...)                             \
    do {                                                 \
        type as = purr_get_##type(&world, e);            \
        __VA_ARGS__;                                     \
        PURR_REQUIRE(purr_set_##type(&world, e, as));    \
    } while (0)

static void ticks(const int count)
{
    for (int i = 0; i < count; i++) purr_world_tick(&world);
}

static void start(void)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
}

static purr_float3 at(const purr_entity e) { return purr_get_Transform(&world, e).localPosition; }
static bool near(const purr_float3 p, const float x, const float z) { return fabsf(p.x - x) <= 0.05f && fabsf(p.z - z) <= 0.05f; }
static Navigation_Obstacle obstacle(const purr_entity e) { return purr_get_Navigation_Obstacle(&world, e); }

// How many ticks the guard takes to a place, and how near it comes on its way to a crate at `crate`, of side `wide`
static int walks(const purr_entity guard, const float x, const float z, const float crate, const float wide, float *clear)
{
    *clear = 100;
    for (int i = 0; i < 600; i++) {
        if (near(at(guard), x, z)) return i;
        ticks(1);
        const purr_float3 p = at(guard);
        *clear = fminf(*clear, hypotf(fmaxf(fabsf(p.x - crate) - wide / 2, 0), fmaxf(fabsf(p.z) - wide / 2, 0)));
    }
    return 600;
}

// The door is shut: the guard goes as far as it, and waits. Opened, it goes through, and around the crate; and shut behind it,
// it's on the other side
PURR_TEST(identity_obstacle_run_a_door)
{
    start();
    const purr_entity guard = find_Guard(), door = find_Door();
    CHANGE(Guard, guard, as.goes = true);
    ticks(50);
    PURR_CHECK(purr_get_Navigation_Agent(&world, guard).way.route.status == Navigation_PathStatus_Partial);
    ticks(250);
    printf("    waits at %.2f %.2f\n", (double)at(guard).x, (double)at(guard).z);
    PURR_CHECK(at(guard).x > 9.2f && at(guard).x < 9.26f && fabsf(at(guard).z) < 0.1f);
    CHANGE(Navigation_Obstacle, door, as.enabled = false);
    float clear;
    const int took = walks(guard, 19, 0, 15, 2, &clear);
    printf("    there in %d ticks, %.2f m from the crate\n", took, (double)clear);
    PURR_CHECK(took < 200 && clear > 0.45f && clear < 0.6f);
    CHANGE(Door, door, as.slams = true);
    CHANGE(Guard, guard, as.post = purr_f3(2, 0, 0), as.goes = true);
    ticks(400);
    PURR_CHECK(obstacle(door).enabled && at(guard).x > 10.24f && at(guard).x < 12);
    purr_world_free(&world);
}

// It's shut in the guard's face, on its way through: from the next tick on there's no way
PURR_TEST(identity_obstacle_run_a_door_shuts_at_once)
{
    start();
    const purr_entity guard = find_Guard(), door = find_Door();
    CHANGE(Navigation_Obstacle, door, as.enabled = false);
    CHANGE(Guard, guard, as.goes = true);
    ticks(50);
    PURR_CHECK(at(guard).x < 7 && purr_get_Navigation_Agent(&world, guard).way.route.status == Navigation_PathStatus_Complete);
    CHANGE(Navigation_Obstacle, door, as.enabled = true);
    ticks(2);
    PURR_CHECK(purr_get_Navigation_Agent(&world, guard).way.route.status == Navigation_PathStatus_Partial);
    ticks(300);
    PURR_CHECK(at(guard).x < 9.76f);
    purr_world_free(&world);
}

// With Auto Repath off it stands where its way ended, until it's sent again: `if (agent.isPathStale) agent.SetDestination(goal);`
PURR_TEST(identity_obstacle_run_auto_repath_off)
{
    start();
    const purr_entity guard = find_Guard(), door = find_Door();
    CHANGE(Guard, guard, as.goes = as.stubborn = true);
    ticks(300);
    PURR_CHECK(purr_get_Guard(&world, guard).lost == 0 && at(guard).x < 9.76f);
    CHANGE(Navigation_Obstacle, door, as.enabled = false);
    ticks(200);
    PURR_CHECK(purr_get_Guard(&world, guard).lost > 100 && at(guard).x < 9.76f);
    CHANGE(Guard, guard, as.looks = true, as.lost = 0);
    float clear;
    const int took = walks(guard, 19, 0, 15, 2, &clear);
    PURR_CHECK(took < 200 && clear > 0.45f && purr_get_Guard(&world, guard).lost <= 2);
    purr_world_free(&world);
}

// One dies in the way: its agent gives way to an obstacle, and the guard goes around where it lies
PURR_TEST(identity_obstacle_run_one_dies)
{
    start();
    const purr_entity guard = find_Guard(), keeper = find_Keeper();
    CHANGE(Transform, keeper, as.localPosition = purr_f3(6, 0, 0));
    ticks(2);
    PURR_CHECK(purr_get_Navigation_Agent(&world, keeper).enabled && !obstacle(keeper).enabled);
    CHANGE(Keeper, keeper, as.dies = true);
    ticks(1);
    PURR_CHECK(!purr_get_Navigation_Agent(&world, keeper).enabled && obstacle(keeper).enabled);
    CHANGE(Guard, guard, as.goes = true, as.post = purr_f3(8.5f, 0, 0));
    float clear = 100;
    for (int i = 0; i < 300; i++) {
        ticks(1);
        clear = fminf(clear, hypotf(at(guard).x - at(keeper).x, at(guard).z - at(keeper).z));
    }
    printf("    %.2f m from it\n", (double)clear);
    PURR_CHECK(near(at(guard), 8.5f, 0) && near(at(keeper), 6, 0) && clear > 0.95f && clear < 1.2f);
    purr_world_free(&world);
}

// Another object turns the door's, through a field, a lookup and a search, and one it made this tick, which is in the way at
// once
PURR_TEST(identity_obstacle_run_others)
{
    start();
    const purr_entity keeper = find_Keeper(), door = find_Door(), crate = find_Crate();
    CHANGE(Keeper, keeper, as.gate = crate, as.door = door, as.shuts = true);
    ticks(1);
    Navigation_Obstacle o = obstacle(crate);
    PURR_CHECK(o.enabled && o.carves && o.size.x == 4 && o.size.y == 2 && o.size.z == 1 && o.radius == 2 && o.height == 2);
    PURR_CHECK(!obstacle(door).enabled && purr_get_Keeper(&world, keeper).shut == 1);
    CHANGE(Transform, keeper, as.localPosition = purr_f3(5, 0, 0));
    CHANGE(Keeper, keeper, as.drops = true);
    ticks(1);
    const purr_entity last = purr_get_Keeper(&world, keeper).last;
    PURR_REQUIRE(purr_has_Navigation_Obstacle(&world, last));
    o = obstacle(last);
    PURR_CHECK(o.enabled && o.carves && !o.onlyStationary && o.size.x == 3 && o.size.y == 3 && o.radius == 1.5f && o.height == 3);
    const purr_entity guard = find_Guard();
    CHANGE(Guard, guard, as.goes = true, as.post = purr_f3(8.5f, 0, 0));
    float clear;
    const int took = walks(guard, 8.5f, 0, 5, 3, &clear);
    PURR_CHECK(took < 200 && clear > 0.45f);
    purr_world_free(&world);
}

// Each member read, and each set
PURR_TEST(identity_obstacle_run_members)
{
    start();
    const purr_entity one = find_Door();
    CHANGE(Door, one, as.asks = true);
    ticks(1);
    Door d = purr_get_Door(&world, one);
    PURR_CHECK(d.wide.x == 0.5f && d.wide.y == 2 && d.wide.z == 4 && d.middle.x == 0 && d.cuts && d.waits && d.kind == 1 && !d.round);
    PURR_CHECK(d.far == 0.1f && d.still == 0.5f && d.goes.x == 0);
    CHANGE(Door, one, as.asks = false, as.tunes = as.round = true);
    ticks(1);
    const Navigation_Obstacle o = obstacle(one);
    PURR_CHECK(o.shape == Navigation_ObstacleShape_Round && o.center.x == 1 && o.center.y == 1);
    PURR_CHECK(o.radius == 1.5f && o.height == 5 && o.size.x == 3 && o.size.y == 5 && o.size.z == 3); // one size, whatever sets it
    PURR_CHECK(!o.carves && !o.onlyStationary && o.moveThreshold == 0.5f && o.timeToStationary == 1);
    purr_world_free(&world);
}

// The obstacles code gives objects, in place of what they had, and takes away again; and ground for those of a size
PURR_TEST(identity_obstacle_run_given_in_code)
{
    start();
    const purr_entity one = find_Crate();
    PURR_REQUIRE(purr_has_Navigation_Obstacle(&world, one));
    PURR_CHECK(obstacle(one).carves && obstacle(one).size.x == 2 && obstacle(one).radius == 1 && obstacle(one).height == 2);
    CHANGE(Crate, one, as.round = true, as.other = one);
    ticks(1);
    Navigation_Obstacle o = obstacle(one);
    PURR_CHECK(o.shape == Navigation_ObstacleShape_Round && o.radius == 0.75f && o.height == 2 && o.size.x == 1.5f && !o.onlyStationary);
    CHANGE(Crate, one, as.lands = true);
    ticks(1);
    o = obstacle(one);
    PURR_CHECK(o.enabled && !o.carves && o.shape == Navigation_ObstacleShape_Box && o.size.x == 1 && o.radius == 0.5f && o.height == 1);
    CHANGE(Crate, one, as.breaks = true);
    ticks(1);
    PURR_CHECK(!purr_has_Navigation_Obstacle(&world, one));
    CHANGE(Crate, one, as.stands = true);
    ticks(1);
    PURR_REQUIRE(purr_has_Navigation_Obstacle(&world, one));
    PURR_CHECK(obstacle(one).size.x == 1 && !obstacle(one).carves);
    CHANGE(Crate, one, as.falls = true);
    ticks(1);
    PURR_CHECK(!purr_has_Navigation_Obstacle(&world, one));
    CHANGE(Crate, one, as.falls = false, as.shuts = true); // (added, and set by the lines after)
    ticks(1);
    PURR_REQUIRE(purr_has_Navigation_Obstacle(&world, one));
    o = obstacle(one);
    PURR_CHECK(o.enabled && o.carves && o.size.x == 3 && o.size.y == 2 && o.size.z == 1 && o.center.y == 1);
    CHANGE(Yard, find_Yard(), as.wider = true);
    ticks(1);
    PURR_CHECK(!purr_get_Yard(&world, find_Yard()).wider);
    purr_world_free(&world);
}
