// The corpus's TowerDefense path, for a game written in C# (compiler/csharp/tests/identity-waypoints, whose lowered
// Purr this is, with its objects.tprefab for what Unity's bake writes of the prefabs and identity_waypoints_scene.purr
// for the scene that holds the Level). Waypoints' Awake keeps its object's children in a static array, by childCount
// and GetChild: Point at (0, 0, 4), Point_2 at (4, 0, 4) and Point_3 at (4, 0, 0), in Unity's order, empty objects
// with no script. The creep's Start takes the first; its Update walks to each in turn at 3 a second, 0.1 a tick at
// thirty ticks a second, and takes the next within 0.2 of one, until the last.
//
// Worked out by hand: the first leg is 4 long, so the creep is within 0.2 of Point after 38 steps; the second, from
// (0, 0, 3.8) to (4, 0, 4), is a little over 4 and the third 4, so each takes 38 or 39 more, and the whole walk about
// 115 ticks and a little under 11.6.

#include "game.h"
#include "purr_test.h"

#include <math.h>

static purr_world world;

static bool the(const char *which, purr_entity *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e)) continue;
        if ((which[0] == 'C' && purr_has_Creep(&world, e)) || (which[0] == 'W' && purr_has_Waypoints(&world, e))) {
            *out = e;
            return true;
        }
    }
    return false;
}

static bool at(const purr_float3 p, const float x, const float y, const float z)
{
    return fabsf(p.x - x) < 1e-4f && fabsf(p.y - y) < 1e-4f && fabsf(p.z - z) < 1e-4f;
}

PURR_TEST(identity_waypoints_the_creep_walks_the_children_in_their_order)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_entity creep = {0}, path = {0};
    for (int i = 0; i < 6 && !(the("Creep", &creep) && the("Waypoints", &path)); i++) purr_world_tick(&world);
    PURR_REQUIRE(the("Creep", &creep) && the("Waypoints", &path));
    // The array is the path's three children, in the order Unity keeps them
    const purr_list kept = world.WaypointsStatics.points;
    PURR_REQUIRE(purr_list_count(kept) == 3);
    purr_entity point[3];
    static const purr_float3 places[] = {{0, 0, 4}, {4, 0, 4}, {4, 0, 0}};
    for (int i = 0; i < 3; i++) {
        point[i] = *(const purr_entity *)purr_list_at(kept, i, sizeof(purr_entity));
        PURR_CHECK(purr_entity_alive(&world.entities, point[i]) && !purr_entity_equal(point[i], path));
        PURR_CHECK(at(purr_get_Transform(&world, point[i]).localPosition, places[i].x, places[i].y, places[i].z));
        PURR_CHECK(!purr_has_Creep(&world, point[i]) && !purr_has_Waypoints(&world, point[i]));
    }
    // Each waypoint is the target in turn, and the creep ends at the last
    int changes = 0, last = 0, ticks = 0;
    for (; ticks < 200 && !purr_get_Creep(&world, creep).done; ticks++) {
        const Creep c = purr_get_Creep(&world, creep);
        PURR_CHECK(c.waypointIndex >= 0 && c.waypointIndex < 3 && purr_entity_equal(c.target, point[c.waypointIndex]));
        if (c.waypointIndex != last) {
            PURR_CHECK(c.waypointIndex == last + 1);
            changes++;
            last = c.waypointIndex;
        }
        purr_world_tick(&world);
    }
    const Creep c = purr_get_Creep(&world, creep);
    PURR_CHECK(c.done && c.waypointIndex == 2 && changes == 2);
    PURR_CHECK(ticks >= 110 && ticks <= 120);
    PURR_CHECK(c.travelled > 11.3f && c.travelled < 11.8f);
    const purr_float3 end = purr_get_Transform(&world, creep).localPosition;
    PURR_CHECK(fabsf(end.x - 4) <= 0.2f && fabsf(end.y) < 1e-4f && fabsf(end.z) <= 0.2f);
    // ...and stays there
    for (int i = 0; i < 10; i++) purr_world_tick(&world);
    PURR_CHECK(at(purr_get_Transform(&world, creep).localPosition, end.x, end.y, end.z));
    purr_world_free(&world);
}
