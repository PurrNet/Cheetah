#include <math.h>
#include <stdio.h>
#include <string.h>

#include "obstacles.h"
#include "purr_test.h"

// What a NavigationObstacle3D is in the match by each of its settings (obstacles.purr), in two halls with a room between them:
// straight through is 12 m, and the other way round 16.9

static purr_world w;
static const float THROUGH = 12;

static void start(bool node)
{
    purr_world_init(&w, 1.0f / 50.0f);
    w.Setup.node = node;
    w.Setup.shape.avoidance_enabled = true;
    w.Setup.shape.avoidance_layers = 1;
    w.Setup.shape.height = 1;
}

static void ticks(int count) { for (int t = 0; t < count; t++) purr_world_tick(&w); }
static void order(Orders what)
{
    w.Setup.order = what;
    ticks(3);
}
static int parts(void) { return purr_list_count(w.Log.parts); }
static const Part *part(int i) { return (const Part *)purr_list_at(w.Log.parts, i, sizeof(Part)); }
static bool through(void) { return w.Log.status == Navigation_PathStatus_Complete && fabsf(w.Log.length - THROUGH) < 0.001f; }
static bool around(void) { return w.Log.status == Navigation_PathStatus_Complete && w.Log.length > THROUGH + 4; }

static void corners(const float (*at)[2], int count)
{
    purr_list_clear(&w.Setup.shape.vertices, sizeof(purr_float3));
    for (int i = 0; i < count; i++) *(purr_float3 *)purr_list_add(&w.Setup.shape.vertices, sizeof(purr_float3), 0) = (purr_float3){at[i][0], 5, at[i][1]};
}
static const float WALL[4][2] = {{-0.2f, -3}, {0.2f, -3}, {0.2f, 3}, {-0.2f, 3}};

// One with nothing set is in nobody's way
PURR_TEST(obstacle_with_no_size)
{
    start(true);
    w.Setup.shape.affect_navigation_mesh = true;
    ticks(4);
    PURR_CHECK(w.Log.has && parts() == 0 && w.Log.entities == 0 && through());
    corners(WALL, 2);
    order(Orders_Set);
    PURR_CHECK(parts() == 0 && through());
    purr_world_free(&w);
}

// Its radius is walked around, and cuts a hole where it affects the ground, as code sets it too
PURR_TEST(obstacle_by_its_radius)
{
    start(true);
    w.Setup.shape.radius = 2.5f;
    w.Setup.shape.avoidance_layers = 6;
    ticks(4);
    PURR_CHECK(parts() == 1 && through() && w.Log.radius == 2.5f);
    const Part *p = part(0);
    PURR_CHECK(p->shape == Navigation_ObstacleShape_Round && p->avoided && !p->carves && !p->volume && p->layers == 6 && !p->pushed);
    PURR_CHECK(p->radius == 2.5f && p->height == 1 && p->center.y == 0.5f);

    w.Setup.shape.affect_navigation_mesh = true;
    order(Orders_Set);
    PURR_CHECK(parts() == 1 && part(0)->carves && part(0)->grows && part(0)->avoided && around());
    w.Setup.shape.avoidance_enabled = false;
    w.Setup.shape.carve_navigation_mesh = true;
    w.Setup.shape.velocity = (purr_float3){1, 0, 2};
    order(Orders_Set);
    PURR_CHECK(parts() == 1 && !part(0)->avoided && !part(0)->grows && part(0)->pushed && part(0)->pushes.z == 2 && around());
    w.Setup.shape.affect_navigation_mesh = false;
    order(Orders_Set);
    PURR_CHECK(parts() == 0 && through());
    purr_world_free(&w);
}

// Its hole isn't wider by the radius of those who walk where it's to carve: there's a way by then
PURR_TEST(obstacle_that_carves)
{
    start(true);
    w.Setup.shape.radius = 1.9f;
    w.Setup.shape.affect_navigation_mesh = true;
    ticks(4);
    PURR_CHECK(around());
    w.Setup.shape.carve_navigation_mesh = true;
    order(Orders_Set);
    PURR_CHECK(w.Log.length > THROUGH && w.Log.length < THROUGH + 2);
    purr_world_free(&w);
}

// Its vertices do the same, whatever their y, and are avoided in 2D alone
PURR_TEST(obstacle_by_its_vertices)
{
    start(true);
    corners(WALL, 4);
    ticks(4);
    PURR_CHECK(parts() == 1 && part(0)->shape == Navigation_ObstacleShape_Outline && part(0)->corners == 4 && part(0)->height == 1 && part(0)->avoided && through());
    w.Setup.shape.affect_navigation_mesh = true;
    order(Orders_Set);
    PURR_CHECK(around());
    w.Setup.shape.affect_navigation_mesh = false;
    w.Setup.shape.use_3d_avoidance = true;
    order(Orders_Set);
    PURR_CHECK(parts() == 0 && through());
    purr_world_free(&w);
}

// Both at once, as Godot has it, and in 3D its radius is a ball whose hole is still there. They go where it goes
PURR_TEST(obstacle_with_more_than_one_part)
{
    start(true);
    corners(WALL, 4);
    w.Setup.shape.radius = 0.5f;
    w.Setup.shape.affect_navigation_mesh = true;
    w.Setup.shape.height = 0.1f;
    ticks(6);
    PURR_CHECK(parts() == 2 && around());
    // (A baked region is above its floor)
    PURR_CHECK(part(0)->shape != part(1)->shape && fabsf(part(0)->height - 0.7f) < 1e-6f);

    w.Setup.shape.use_3d_avoidance = true;
    order(Orders_Set);
    PURR_CHECK(parts() == 3 && around());
    int balls = 0;
    for (int i = 0; i < parts(); i++) {
        if (part(i)->shape == Navigation_ObstacleShape_Ball) balls += part(i)->avoided && part(i)->volume && !part(i)->carves;
        else PURR_CHECK(!part(i)->avoided && part(i)->carves);
    }
    PURR_CHECK(balls == 1);
    purr_list_clear(&w.Setup.shape.vertices, sizeof(purr_float3));
    w.Setup.shape.affect_navigation_mesh = false;
    order(Orders_Set);
    PURR_CHECK(parts() == 1 && part(0)->shape == Navigation_ObstacleShape_Ball && through());
    order(Orders_Lose);
    PURR_CHECK(w.Log.entities == 0 && !w.Log.has);
    purr_world_free(&w);

    // The vertices are a part of its own beside the radius, and its place is the node's
    start(true);
    corners(WALL, 4);
    w.Setup.shape.radius = 0.1f;
    w.Setup.shape.affect_navigation_mesh = true;
    w.Setup.at = (purr_float3){0, 0, 20};
    ticks(6);
    PURR_CHECK(parts() == 2 && through());
    purr_world_free(&w);
}

// How it's turned and sized: by its turn about y, and as wide as the most it's sized by
PURR_TEST(obstacle_turned_and_sized)
{
    start(true);
    corners(WALL, 4);
    w.Setup.shape.affect_navigation_mesh = true;
    w.Setup.turn = (purr_quaternion){{0, sqrtf(0.5f), 0, sqrtf(0.5f)}};
    ticks(4);
    PURR_CHECK(!around());
    purr_world_free(&w);

    start(true);
    w.Setup.shape.radius = 0.5f;
    w.Setup.shape.affect_navigation_mesh = true;
    w.Setup.scale = (purr_float3){1, 1, 5};
    ticks(4);
    PURR_CHECK(around());
    purr_world_free(&w);
}

// Given to an object by code, changed the same way, and taken
PURR_TEST(obstacle_from_code)
{
    start(false);
    ticks(2);
    PURR_CHECK(!w.Log.has);
    w.Setup.shape.radius = 2.5f;
    w.Setup.shape.affect_navigation_mesh = true;
    order(Orders_Give);
    PURR_CHECK(w.Log.has && parts() == 1 && around());
    corners(WALL, 4);
    order(Orders_Give);
    ticks(1);
    PURR_CHECK(parts() == 2 && around());
    order(Orders_Take);
    PURR_CHECK(!w.Log.has && w.Log.entities == 0 && through());
    order(Orders_Take);
    order(Orders_Give);
    ticks(1);
    PURR_CHECK(parts() == 2 && around());
    order(Orders_Lose);
    PURR_CHECK(w.Log.entities == 0 && through());
    purr_world_free(&w);
}

// Given and taken away in one tick, the last word counts, and no part is left of one that's gone
PURR_TEST(obstacle_given_and_taken_in_one_tick)
{
    for (int had = 0; had < 2; had++)
        for (int of = 0; of < 14; of++) {
            start(false);
            w.Setup.shape.radius = 0.5f;
            corners(WALL, 4);
            ticks(2);
            if (had) order(Orders_Give);
            PURR_CHECK(parts() == (had ? 2 : 0));
            w.Setup.shape.radius = 2.5f;
            w.Setup.shape.affect_navigation_mesh = true;
            const int count = of < 2 ? 1 : of < 6 ? 2 : 3, first = of < 2 ? 0 : of < 6 ? 2 : 6;
            Orders last = Orders_None;
            for (int i = 0; i < count; i++) *(Orders *)purr_list_add(&w.Setup.also, sizeof(Orders), 0) = last = ((of - first) >> i) & 1 ? Orders_Give : Orders_Take;
            ticks(1);
            purr_list_clear(&w.Setup.also, sizeof(Orders));
            ticks(4);
            const bool there = last == Orders_Give;
            if (w.Log.has != there || w.Log.entities != (there ? 2 : 0) || !(there ? around() : through())) printf("    %s, %d said, no. %d: %d, %d parts\n", had ? "one there" : "none there", count, of - first, w.Log.has, w.Log.entities);
            PURR_CHECK(w.Log.has == there && w.Log.entities == (there ? 2 : 0) && (there ? around() : through()));
        }
    purr_world_free(&w);
}

// A node that doesn't process has none, as Godot's own is paused with it
PURR_TEST(obstacle_of_a_node_turned_off)
{
    start(true);
    w.Setup.shape.radius = 2.5f;
    w.Setup.shape.affect_navigation_mesh = true;
    ticks(4);
    PURR_CHECK(around());
    order(Orders_Off);
    PURR_CHECK(parts() == 0 && through());
    order(Orders_On);
    PURR_CHECK(parts() == 1 && around());
    purr_world_free(&w);
}

// A region that's off is no ground, and one on other layers is that of others
PURR_TEST(region_switched)
{
    start(false);
    ticks(4);
    PURR_CHECK(through());
    w.Setup.enabled = false;
    order(Orders_Region);
    PURR_CHECK(around());
    w.Setup.enabled = true;
    order(Orders_Region);
    PURR_CHECK(through());
    w.Setup.layers = 8;
    order(Orders_Region);
    PURR_CHECK(around());
    w.Setup.layers = 2;
    order(Orders_Region);
    PURR_CHECK(through());
    order(Orders_LoseRegion);
    PURR_CHECK(around());
    purr_world_free(&w);
}
