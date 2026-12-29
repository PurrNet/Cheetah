#include <math.h>

#include "baked.h"
#include "purr_test.h"

// NavMeshes baked in an engine's editor, in a match (baked.purr): what the baker (compiler/src/bake_navmeshes.c) wrote of
// levels.purrbake, and what code that asks them gets.

static purr_world w;

enum { WALKER, GRID, APART, TOLL, TURNED, NOBODY, REGIONS, DECK, SLANT };

static void start(void)
{
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
}

static void ask(int agent, purr_float3 from, purr_float3 to, int mask)
{
    w.Ask.agent = agent;
    w.Ask.from = from;
    w.Ask.to = to;
    w.Ask.mask = mask;
    purr_world_tick(&w);
}

static int corners(void) { return purr_list_count(w.Ask.corners); }
static bool near(purr_float3 p, float x, float y, float z)
{
    return fabsf(p.x - x) < 2e-3f && fabsf(p.y - y) < 2e-3f && fabsf(p.z - z) < 2e-3f;
}
static bool at(int i, float x, float y, float z) { return near(*(const purr_float3 *)purr_list_at(w.Ask.corners, i, sizeof(purr_float3)), x, y, z); }

PURR_TEST(baked_a_row_is_what_build_makes_of_its_triangles)
{
    start();
    PURR_CHECK(w.Ask.built);
    PURR_CHECK(w.Ask.gridJoined == 0);
    PURR_CHECK(w.Ask.joined == 4); // the wide tile, cut in two, and the two beside it
}

PURR_TEST(baked_tiles_that_meet_part_way_along_a_side_and_a_step_up_are_joined)
{
    start();
    ask(WALKER, purr_f3(1, 0, 1), purr_f3(7, 0.3f, 3), -1);
    PURR_CHECK(w.Ask.status == Navigation_PathStatus_Complete && !w.Ask.blocked);
    PURR_CHECK(corners() == 2 && at(0, 1, 0, 1) && at(1, 7, 0.3f, 3));
    ask(WALKER, purr_f3(1, 0, 0.5f), purr_f3(7, 0.3f, 0.5f), -1); // by the other tile
    PURR_CHECK(w.Ask.status == Navigation_PathStatus_Complete && corners() == 2);
    ask(WALKER, purr_f3(1, 0, 1), purr_f3(7, 3, 3), -1); // the floor over them
    PURR_CHECK(w.Ask.status == Navigation_PathStatus_Partial);
    ask(WALKER, purr_f3(7, 0.3f, 1), purr_f3(11, 1, 1), -1); // 0.7 up, more than a step
    PURR_CHECK(w.Ask.status == Navigation_PathStatus_Partial && w.Ask.blocked && near(w.Ask.hit, 8, 0.3f, 1));
}

// Unreal's rule for a pawn, whose three sizes here are 0.35 by 1.44, 1 by 2 and 0.35 by 3: the others have none
PURR_TEST(baked_the_ground_someone_fits_is_the_smallest_agents)
{
    static const struct { float radius, height; int whose; } sizes[] = {
        {0.3f, 1.2f, WALKER}, {0.35f, 1.44f, WALKER}, {0.34f, 1.76f, TOLL}, {0.5f, 1.4f, GRID}, {1, 2, GRID},
        {1.2f, 2.2f, GRID}, {0.3f, 4, TOLL}, {5, 1, GRID},
    };
    start();
    for (int i = 0; i < (int)(sizeof sizes / sizeof *sizes); i++) {
        w.Ask.radius = sizes[i].radius;
        w.Ask.height = sizes[i].height;
        ask(WALKER, purr_f3(1, 0, 1), purr_f3(7, 0, 1), -1);
        PURR_CHECK(w.Ask.fits == sizes[i].whose);
    }
}

PURR_TEST(baked_a_walker_finds_its_way_as_it_spawns)
{
    start();
    PURR_CHECK(w.Ask.first == 2 && w.Ask.early == 2);
}

PURR_TEST(baked_areas_cost_as_they_do_to_each_other)
{
    start();
    ask(GRID, purr_f3(0.5f, 0, 1.5f), purr_f3(3.5f, 0, 1.5f), -1); // ten times as dear through the middle: round it
    PURR_CHECK(w.Ask.status == Navigation_PathStatus_Complete);
    PURR_CHECK(corners() == 4 && at(1, 1, 0, 1) && at(2, 3, 0, 1));
}

PURR_TEST(baked_walking_into_an_area_costs_once)
{
    start();
    ask(TOLL, purr_f3(1, 0, 1), purr_f3(5, 0, 1), -1); // the way round is 8 m longer, and the toll 20
    PURR_CHECK(w.Ask.status == Navigation_PathStatus_Complete);
    PURR_CHECK(corners() == 4 && at(1, 2, 0, 4) && at(2, 4, 0, 4));
    ask(TOLL, purr_f3(3, 0, 1), purr_f3(5, 0, 1), -1); // in it already
    PURR_CHECK(corners() == 2);
}

PURR_TEST(baked_regions_within_reach_are_joined_and_walked_by_their_layers)
{
    start();
    ask(APART, purr_f3(1, 0, 1), purr_f3(7, 0, 1), -1); // 0.2 apart, and triangles that face down
    PURR_CHECK(w.Ask.status == Navigation_PathStatus_Complete);
    ask(APART, purr_f3(1, 0, 1), purr_f3(11, 0, 1), -1); // 0.4: too far
    PURR_CHECK(w.Ask.status == Navigation_PathStatus_Partial);
    ask(APART, purr_f3(1, 0, 1), purr_f3(7, 0, 1), 1); // the middle one is walked by 2 and 4
    PURR_CHECK(w.Ask.status == Navigation_PathStatus_Partial); // the nearest it could go is the last region's, out of reach
    PURR_CHECK(w.Ask.found && near(w.Ask.near, 1, 0, 1));
    ask(APART, purr_f3(1, 0, 1), purr_f3(7, 0, 1), 4);
    PURR_CHECK(w.Ask.found && near(w.Ask.near, 4.2f, 0, 1));
    ask(APART, purr_f3(1, 0, 1), purr_f3(7, 0, 1), 8); // no area
    PURR_CHECK(!w.Ask.found && w.Ask.status == Navigation_PathStatus_Invalid && corners() == 0 && w.Ask.blocked);
}

PURR_TEST(baked_a_region_is_joined_to_others_and_not_to_itself_over_a_wall)
{
    start();
    ask(REGIONS, purr_f3(1, 0, 1), purr_f3(7, 0, 1), -1); // two floors of one region, a wall 0.1 thick between them
    PURR_CHECK(w.Ask.status == Navigation_PathStatus_Partial && w.Ask.blocked && near(w.Ask.hit, 4, 0, 1));
    ask(REGIONS, purr_f3(5, 0, 1), purr_f3(11, 0.2f, 1), -1); // as far from the next region
    PURR_CHECK(w.Ask.status == Navigation_PathStatus_Complete && corners() == 2);
    ask(REGIONS, purr_f3(9, 0.2f, 1), purr_f3(15, 0.2f, 1), -1); // one that keeps apart
    PURR_CHECK(w.Ask.status == Navigation_PathStatus_Partial && w.Ask.blocked && near(w.Ask.hit, 12, 0.2f, 1));
    ask(REGIONS, purr_f3(13, 0.2f, 1), purr_f3(19, 0.2f, 1), -1); // two that do, whose corners are the same
    PURR_CHECK(w.Ask.status == Navigation_PathStatus_Complete && corners() == 2);
}

// Ground 2 wide under a deck 3 up, whose ramp is beside it: along the ground, round the ramp's foot, up it and back
PURR_TEST(baked_a_path_ends_on_the_floor_it_was_asked_for)
{
    start();
    ask(DECK, purr_f3(1, 0, 1), purr_f3(4, 3, 1), -1);
    PURR_CHECK(w.Ask.status == Navigation_PathStatus_Complete);
    PURR_CHECK(corners() == 4 && at(0, 1, 0, 1) && at(1, 12, 0, 2) && at(2, 6, 3, 2) && at(3, 4, 3, 1));
    ask(DECK, purr_f3(4, 0, 1), purr_f3(4, 3, 1), -1); // from right under it
    PURR_CHECK(corners() == 4 && at(0, 4, 0, 1) && at(1, 12, 0, 2) && at(2, 6, 3, 2) && at(3, 4, 3, 1));
    ask(DECK, purr_f3(4, 3, 1), purr_f3(3, 0, 1), -1);
    PURR_CHECK(corners() == 4 && at(1, 6, 3, 2) && at(2, 12, 0, 2) && at(3, 3, 0, 1));
    ask(DECK, purr_f3(4, 0, 1), purr_f3(10, 0, 1), -1);
    PURR_CHECK(corners() == 2 && !w.Ask.blocked);
    ask(DECK, purr_f3(4, 3, 1), purr_f3(10, 3, 1), -1); // a ray over the deck stops where it ends, whatever is under it
    PURR_CHECK(w.Ask.blocked && near(w.Ask.hit, 6, 3, 1));
}

PURR_TEST(baked_a_ray_goes_over_a_gap_at_a_slant)
{
    start();
    ask(SLANT, purr_f3(3, 0, 1), purr_f3(7, 0, 4.9f), -1); // out over one piece of the border and in by the next
    PURR_CHECK(!w.Ask.blocked && near(w.Ask.hit, 7, 0, 4.9f) && corners() == 2);
    ask(SLANT, purr_f3(7, 0, 4.9f), purr_f3(3, 0, 1), -1); // and back
    PURR_CHECK(!w.Ask.blocked && near(w.Ask.hit, 3, 0, 1));
    ask(SLANT, purr_f3(3, 0, 1), purr_f3(12, 0, 9.775f), -1); // ...to where the ground ends
    PURR_CHECK(w.Ask.blocked && near(w.Ask.hit, 8, 0, 5.875f));
    ask(SLANT, purr_f3(3, 0, 7), purr_f3(7, 0, 10.9f), -1); // past the border's end
    PURR_CHECK(w.Ask.blocked && near(w.Ask.hit, 4, 0, 7.975f) && w.Ask.status == Navigation_PathStatus_Complete);
    ask(SLANT, purr_f3(4, 0, 1), purr_f3(7, 0, 1), -1); // from the border itself
    PURR_CHECK(!w.Ask.blocked && near(w.Ask.hit, 7, 0, 1));
    ask(SLANT, purr_f3(4.2f, 0, 3), purr_f3(1, 0, 3), -1);
    PURR_CHECK(!w.Ask.blocked && near(w.Ask.hit, 1, 0, 3));
    ask(SLANT, purr_f3(3, 0, 1), purr_f3(4.1f, 0, 1), -1); // into the gap
    PURR_CHECK(!w.Ask.blocked && near(w.Ask.hit, 4.1f, 0, 1));
}

PURR_TEST(baked_a_surface_is_where_its_entity_is)
{
    start();
    // Turned a quarter: along -x from (100, 5, 0), 2 wide along z. Its entity's scale isn't the NavMesh's
    ask(TURNED, purr_f3(99, 5, 1), purr_f3(93, 5, 1), -1);
    PURR_CHECK(w.Ask.status == Navigation_PathStatus_Complete && corners() == 2 && at(0, 99, 5, 1) && at(1, 93, 5, 1));
    ask(TURNED, purr_f3(99, 5, 1), purr_f3(80, 5, 1), -1);
    PURR_CHECK(w.Ask.blocked && near(w.Ask.hit, 92, 5, 1));
    ask(TURNED, purr_f3(201, 0, 1), purr_f3(201, 0, 7), -1); // the same NavMesh, at the surface's own place
    PURR_CHECK(w.Ask.status == Navigation_PathStatus_Complete && at(1, 201, 0, 7));
    ask(TURNED, purr_f3(201, 0, 1), purr_f3(93, 5, 1), -1); // two surfaces: as near as this one goes
    PURR_CHECK(w.Ask.status == Navigation_PathStatus_Partial && corners() == 2);
}

PURR_TEST(baked_a_surface_thats_off_isnt_asked)
{
    start();
    w.Ask.off = true;
    purr_world_tick(&w);
    ask(TURNED, purr_f3(99, 5, 1), purr_f3(93, 5, 1), -1);
    PURR_CHECK(w.Ask.found && near(w.Ask.near, 200, 0, 1));
    w.Ask.off = false;
    purr_world_tick(&w);
    ask(TURNED, purr_f3(99, 5, 1), purr_f3(93, 5, 1), -1);
    PURR_CHECK(w.Ask.found && near(w.Ask.near, 99, 5, 1));
}

PURR_TEST(baked_no_navmesh_for_an_agent_type_is_no_path)
{
    start();
    ask(NOBODY, purr_f3(1, 0, 1), purr_f3(7, 0, 1), -1);
    PURR_CHECK(!w.Ask.found && w.Ask.status == Navigation_PathStatus_Invalid && w.Ask.blocked && near(w.Ask.near, 1, 0, 1));
}
