#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// Paths over shapes cut from a 10 by 10 grid of 1 m cells (game.purr), each case run in one tick: the corners found,
// against the ones the shape has.

static purr_world w;

static void run(int action)
{
    purr_world_init(&w, 1.0f / 60.0f);
    w.Fixture.action = action;
    purr_world_tick(&w);
}

static int corners(void) { return purr_list_count(w.Fixture.corners); }
static purr_float3 corner(int i) { return *(const purr_float3 *)purr_list_at(w.Fixture.corners, i, sizeof(purr_float3)); }
static bool at(purr_float3 p, float x, float z)
{
    return fabsf(p.x - x) < 1e-4f && fabsf(p.y) < 1e-4f && fabsf(p.z - z) < 1e-4f;
}

PURR_TEST(navigation_an_l_corridor_turns_at_its_inner_corner)
{
    run(1);
    PURR_CHECK(w.Fixture.built && w.Fixture.status == Navigation_PathStatus_Complete);
    PURR_CHECK(corners() == 3 && at(corner(0), 9, 1) && at(corner(1), 2, 2) && at(corner(2), 1, 9));
}

PURR_TEST(navigation_open_ground_is_one_straight_line)
{
    run(2); // the triangles A* goes through bend; the line through them is straightened
    PURR_CHECK(w.Fixture.status == Navigation_PathStatus_Complete);
    PURR_CHECK(corners() == 2 && at(corner(0), 1, 1) && at(corner(1), 8.5f, 7.5f));
}

PURR_TEST(navigation_an_area_left_out_or_dear_is_gone_around)
{
    run(3); // area 1 not in the mask: through the gap at x 8
    PURR_CHECK(w.Fixture.status == Navigation_PathStatus_Complete);
    PURR_CHECK(corners() == 4 && at(corner(1), 8, 4) && at(corner(2), 8, 6) && at(corner(3), 1, 9));
    run(4); // area 1 costs 100 a metre: the same way round
    PURR_CHECK(w.Fixture.status == Navigation_PathStatus_Complete);
    PURR_CHECK(corners() == 4 && at(corner(1), 8, 4) && at(corner(2), 8, 6));
    run(5); // every area, all at 1: straight across
    PURR_CHECK(corners() == 2 && at(corner(1), 1, 9));
}

PURR_TEST(navigation_an_island_out_of_reach_is_a_partial_path)
{
    run(6);
    PURR_CHECK(w.Fixture.status == Navigation_PathStatus_Partial);
    PURR_CHECK(corners() == 2 && at(corner(0), 1, 1) && at(corner(1), 3, 3)); // as near the end as can be walked
}

PURR_TEST(navigation_a_ray_along_the_surface_stops_at_its_edge)
{
    run(7); // from the L's front arm, out across where its inner corner cut the ground away
    PURR_CHECK(w.Fixture.hit && fabsf(w.Fixture.at.x - 2.625f) < 1e-4f && fabsf(w.Fixture.at.z - 2) < 1e-4f);
    run(8); // open ground: it gets there; and a point above the surface comes down onto it
    PURR_CHECK(!w.Fixture.hit && at(w.Fixture.at, 8, 3));
    PURR_CHECK(w.Fixture.nearest >= 0 && corners() == 1 && at(corner(0), 5.5f, 5.5f));
    run(13); // starting directly on a shared diagonal, edge, or vertex must not false-hit
    PURR_CHECK(!w.Fixture.hit && corners() == 3 && at(corner(0), 8, 1.5f) && at(corner(1), 8, 1.5f) && at(corner(2), 8, 2));
}

// The measure of its speed: 1,000 paths across a 100 by 100 cell surface with pillars, timed, and
// a hash of every corner they found, which a faster search must not change
PURR_TEST(navigation_a_thousand_paths_over_a_big_surface)
{
    purr_world_init(&w, 1.0f / 60.0f);
    w.Fixture.action = 10;
    uint64_t began = purr_time_now_ns();
    purr_world_tick(&w);
    double build_ms = (double)(purr_time_now_ns() - began) / 1e6;
    PURR_CHECK(w.Fixture.built);
    PURR_CHECK(w.Fixture.nearest >= 0 && corners() == 2 && at(corner(0), 0, 100) && at(corner(1), 100, 0));
    w.Fixture.action = 11;
    began = purr_time_now_ns();
    purr_world_tick(&w);
    double paths_ms = (double)(purr_time_now_ns() - began) / 1e6;
    int count = purr_list_count(w.Fixture.all);
    uint64_t hash = 1469598103934665603ull;
    for (int i = 0; i < count; i++) // element by element: a long list is kept in chunks
    {
        const unsigned char *bytes = (const unsigned char *)purr_list_at(w.Fixture.all, i, sizeof(purr_float3));
        for (size_t b = 0; b < sizeof(purr_float3); b++) hash = (hash ^ bytes[b]) * 1099511628211ull;
    }
    printf("    %d triangles built in %.2f ms; 1,000 paths in %.2f ms (%.1f us a path), %d corners, hash %016llx\n",
        purr_list_count(w.Fixture.mesh.indices) / 3, build_ms, paths_ms, paths_ms, count, (unsigned long long)hash);
    // the corners the search through every triangle found, before the buckets
    PURR_CHECK(count == 3540 && hash == 0x7d1e8064f965c79bull);
}

// The search alone, as the package runs it (action 12), against the same A* written by hand in C over the same
// triangles, arrays and math: how much of a search is the generated code's own
typedef struct hand_search {
    int n;
    const int32_t *neighbors, *areas;
    const purr_float3 *middles, *centers;
    float *cost, *keys;
    int32_t *came, *heap;
    purr_float3 *at;
    unsigned char *closed;
} hand_search;

static bool hand_before(const hand_search *s, int a, int b)
{
    return s->keys[a] < s->keys[b] || (s->keys[a] == s->keys[b] && s->heap[a] < s->heap[b]);
}

static void hand_swap(hand_search *s, int a, int b)
{
    const int32_t h = s->heap[a];
    s->heap[a] = s->heap[b];
    s->heap[b] = h;
    const float k = s->keys[a];
    s->keys[a] = s->keys[b];
    s->keys[b] = k;
}

// The route's length, as the package's Search finds it
static int hand_route(hand_search *s, int start, int goal, purr_float3 from, purr_float3 to)
{
    for (int i = 0; i < s->n; i++) {
        s->cost[i] = -1;
        s->came[i] = -1;
        s->closed[i] = 0;
    }
    int count = 0;
    s->cost[start] = 0;
    s->at[start] = from;
    s->heap[count] = start;
    s->keys[count++] = purr_distance_f3(from, to);
    int nearest = start;
    float nearest_sq = purr_lengthsq_f3(purr_sub_f3(s->centers[start], to));
    while (count > 0) {
        const int t = s->heap[0];
        hand_swap(s, 0, --count);
        for (int i = 0;;) {
            const int l = i * 2 + 1, r = l + 1;
            int least = i;
            if (l < count && hand_before(s, l, least)) least = l;
            if (r < count && hand_before(s, r, least)) least = r;
            if (least == i) break;
            hand_swap(s, i, least);
            i = least;
        }
        if (s->closed[t]) continue;
        s->closed[t] = 1;
        if (t == goal) {
            nearest = goal;
            break;
        }
        const float sq = purr_lengthsq_f3(purr_sub_f3(s->centers[t], to));
        if (sq < nearest_sq || (sq == nearest_sq && t < nearest)) {
            nearest = t;
            nearest_sq = sq;
        }
        for (int e = 0; e < 3; e++) {
            const int next = s->neighbors[t * 3 + e];
            // mask -1: every area from 0 to 31 walkable; no costs, so each a metre's cost 1
            if (next < 0 || s->closed[next] || s->areas[next] < 0 || s->areas[next] >= 32) continue;
            const purr_float3 middle = s->middles[t * 3 + e];
            const float g = s->cost[t] + purr_distance_f3(s->at[t], middle) * 1.0f;
            if (s->cost[next] >= 0 && g >= s->cost[next]) continue;
            s->cost[next] = g;
            s->came[next] = t;
            s->at[next] = middle;
            int i = count++;
            s->heap[i] = next;
            s->keys[i] = g + purr_distance_f3(middle, to);
            while (i > 0 && hand_before(s, i, (i - 1) / 2)) {
                hand_swap(s, i, (i - 1) / 2);
                i = (i - 1) / 2;
            }
        }
    }
    int length = 0;
    for (int t = nearest; t >= 0; t = s->came[t]) length++;
    return length;
}

static void *hand_copy(purr_list l, size_t size)
{
    const int count = purr_list_count(l);
    unsigned char *out = malloc((size_t)count * size);
    for (int i = 0; i < count; i++) memcpy(out + (size_t)i * size, purr_list_at(l, i, (uint32_t)size), size);
    return out;
}

PURR_TEST(navigation_the_search_against_a_handwritten_one)
{
    purr_world_init(&w, 1.0f / 60.0f);
    w.Fixture.action = 10;
    purr_world_tick(&w);
    PURR_REQUIRE(w.Fixture.built && purr_list_count(w.Fixture.mesh.costs) == 0);
    w.Fixture.action = 12;
    uint64_t began = purr_time_now_ns();
    purr_world_tick(&w);
    const double package_ms = (double)(purr_time_now_ns() - began) / 1e6;
    PURR_REQUIRE(purr_list_count(w.Fixture.routes) == 1000);
    // The same searches ten a tick: what each leaves in the scratch area is let go between
    double split_ms = 0;
    w.Fixture.many = 10;
    for (int first = 0; first < 1000; first += 10) {
        w.Fixture.first = first;
        w.Fixture.action = 12;
        began = purr_time_now_ns();
        purr_world_tick(&w);
        split_ms += (double)(purr_time_now_ns() - began) / 1e6;
    }
    PURR_REQUIRE(purr_list_count(w.Fixture.routes) == 1000); // its first ten cleared the lists

    const int n = purr_list_count(w.Fixture.mesh.centers);
    int32_t *heap_room = malloc((size_t)n * 3u * sizeof(int32_t));
    float *key_room = malloc((size_t)n * 3u * sizeof(float));
    PURR_REQUIRE(purr_list_count(w.Fixture.mesh.areas) == n);
    // Where A* enters a triangle across edge e: the edge's middle, worked out once (the package works it out as it goes)
    const purr_float3 *vertices = hand_copy(w.Fixture.mesh.vertices, sizeof(purr_float3));
    const int32_t *indices = hand_copy(w.Fixture.mesh.indices, sizeof(int32_t));
    purr_float3 *middles = malloc((size_t)n * 3u * sizeof(purr_float3));
    for (int t = 0; t < n; t++) {
        for (int e = 0; e < 3; e++) {
            const purr_float3 a = vertices[indices[t * 3 + e]], b = vertices[indices[t * 3 + (e + 1) % 3]];
            middles[t * 3 + e] = purr_f3((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, (a.z + b.z) * 0.5f);
        }
    }
    hand_search s = {n, hand_copy(w.Fixture.mesh.neighbors, sizeof(int32_t)), hand_copy(w.Fixture.mesh.areas, sizeof(int32_t)),
        middles, hand_copy(w.Fixture.mesh.centers, sizeof(purr_float3)),
        malloc((size_t)n * sizeof(float)), key_room, malloc((size_t)n * sizeof(int32_t)), heap_room,
        malloc((size_t)n * sizeof(purr_float3)), malloc((size_t)n)};
    const int32_t *ends = hand_copy(w.Fixture.ends, sizeof(int32_t));
    const purr_float3 *points = hand_copy(w.Fixture.points, sizeof(purr_float3));
    int same = 0;
    began = purr_time_now_ns();
    for (int i = 0; i < 1000; i++) {
        const int length = hand_route(&s, ends[i * 2], ends[i * 2 + 1], points[i * 2], points[i * 2 + 1]);
        same += length == *(const int32_t *)purr_list_at(w.Fixture.routes, i, sizeof(int32_t));
    }
    const double hand_ms = (double)(purr_time_now_ns() - began) / 1e6;
    printf("    1,000 searches over %d triangles: the package's %.2f ms (ten a tick %.2f ms), by hand in C %.2f ms (%.1fx)\n",
        n, package_ms, split_ms, hand_ms, package_ms / hand_ms);
    PURR_CHECK(same == 1000); // the same routes
    free((void *)vertices);
    free((void *)indices);
    free((void *)s.neighbors);
    free((void *)s.areas);
    free((void *)s.middles);
    free((void *)s.centers);
    free(s.cost);
    free(s.keys);
    free(s.came);
    free(s.heap);
    free(s.at);
    free(s.closed);
    free((void *)ends);
    free((void *)points);
}

PURR_TEST(navigation_tiles_of_a_grid_meet_where_their_corners_do)
{
    run(14); // each tile's own vertices: joined by where they are, so the path goes round the wall's top at z 5.6
    PURR_CHECK(w.Fixture.built && w.Fixture.status == Navigation_PathStatus_Complete);
    PURR_REQUIRE(corners() == 4);
    PURR_CHECK(at(corner(0), 0.35f, 0.35f) && at(corner(3), 6.65f, 0.35f));
    PURR_CHECK(fabsf(corner(1).x - 3.5f) < 1e-3f && fabsf(corner(1).z - 5.6f) < 1e-3f);
    PURR_CHECK(fabsf(corner(2).x - 4.2f) < 1e-3f && fabsf(corner(2).z - 5.6f) < 1e-3f);
}

PURR_TEST(navigation_a_broken_mesh_finds_nothing)
{
    run(9);
    PURR_CHECK(!w.Fixture.built && w.Fixture.status == Navigation_PathStatus_Invalid && corners() == 0);
}
