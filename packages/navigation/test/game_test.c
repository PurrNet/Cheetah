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

// A hash of a list of points, element by element: a long list is kept in chunks
static uint64_t hash_of(purr_list points)
{
    uint64_t hash = 1469598103934665603ull;
    for (int i = 0; i < purr_list_count(points); i++)
    {
        const unsigned char *bytes = (const unsigned char *)purr_list_at(points, i, sizeof(purr_float3));
        for (size_t b = 0; b < sizeof(purr_float3); b++) hash = (hash ^ bytes[b]) * 1099511628211ull;
    }
    return hash;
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

#ifndef NAVIGATION_CALLS // (the package before it searched such ground by points along its edges)
PURR_TEST(navigation_a_path_past_a_gate_doesnt_cut_its_corner)
{
    run(19); // a corner on its edge isn't in it: straight on from there is into it
    PURR_CHECK(w.Fixture.status == Navigation_PathStatus_Complete);
    PURR_CHECK(corners() == 4 && at(corner(1), 2, 2) && at(corner(2), 4, 2) && at(corner(3), 5, 3));
}

// What the path costs that has these corners, by the cells of the patchwork (game.purr) that each piece of it is over. One along the line
// between two cells is over either
static double by_cells(const purr_list *all, int first, int count)
{
    static const double METRE[] = {1, 5, 2}, INTO[] = {0, 0, 1};
    double cost[3] = {-1, -1, -1}; // of having come over each kind of ground, below 0 for none
    for (int c = first + 1; c < first + count; c++) {
        const purr_float3 a = *(const purr_float3 *)purr_list_at(*all, c - 1, sizeof a), b = *(const purr_float3 *)purr_list_at(*all, c, sizeof b);
        const double dx = (double)b.x - (double)a.x, dz = (double)b.z - (double)a.z, far = hypot(dx, dz);
        double cuts[128];
        int n = 0;
        cuts[n++] = 0, cuts[n++] = 1;
        for (int line = 0; line <= 30; line++) {
            const double x = dx ? (line - (double)a.x) / dx : -1, z = dz ? (line - (double)a.z) / dz : -1;
            if (x > 0 && x < 1) cuts[n++] = x;
            if (z > 0 && z < 1) cuts[n++] = z;
        }
        for (int i = 1; i < n; i++)
            for (int k = i; k > 0 && cuts[k - 1] > cuts[k]; k--) { const double t = cuts[k]; cuts[k] = cuts[k - 1], cuts[k - 1] = t; }
        for (int i = 1; i < n; i++) {
            const double length = (cuts[i] - cuts[i - 1]) * far, on = (cuts[i] + cuts[i - 1]) / 2;
            if (length < 0.002) continue; // (which is no more than touching it)
            const double x = (double)a.x + dx * on, z = (double)a.z + dz * on;
            bool over[3] = {0};
            for (int side = 0; side < 4; side++) {
                const int cx = (int)floor(x + (side % 2 ? 1e-4 : -1e-4)), cz = (int)floor(z + (side / 2 ? 1e-4 : -1e-4));
                if (cx < 0 || cz < 0 || cx >= 30 || cz >= 30) continue;
                over[(cx * 7 + cz * 13 + cx * cz * 5) % 11 < 4 ? 1 : (cx / 4 + cz / 3) % 3 == 0 ? 2 : 0] = true;
            }
            const bool begins = cost[0] < 0 && cost[1] < 0 && cost[2] < 0;
            double next[3] = {-1, -1, -1};
            for (int into = 0; into < 3; into++)
                for (int from = 0; from < 3 && over[into]; from++) {
                    if (!begins && cost[from] < 0) continue;
                    const double all_of_it = (begins ? 0 : cost[from] + (from != into ? INTO[into] : 0)) + length * METRE[into];
                    if (next[into] < 0 || all_of_it < next[into]) next[into] = all_of_it;
                }
            memcpy(cost, next, sizeof cost);
        }
    }
    double least = -1;
    for (int k = 0; k < 3; k++)
        if (cost[k] >= 0 && (least < 0 || cost[k] < least)) least = cost[k];
    return least;
}

// What going from (1, 1) to (9, 8) costs through (5, z), where it's three times as dear past x 5
static double bent(double z) { return sqrt(16 + (z - 1) * (z - 1)) + 3 * sqrt(16 + (8 - z) * (8 - z)); }

PURR_TEST(navigation_a_path_bends_where_it_goes_into_dearer_ground)
{
    run(15);
    PURR_CHECK(w.Fixture.status == Navigation_PathStatus_Complete);
    double low = 1, high = 8;
    for (int i = 0; i < 100; i++)
    {
        const double a = low + (high - low) / 3, b = high - (high - low) / 3;
        if (bent(a) < bent(b)) high = b;
        else low = a;
    }
    PURR_CHECK(corners() == 3 && fabs(corner(1).x - 5) < 1e-4);
    PURR_CHECK(bent(corner(1).z) <= bent(low) * 1.001); // next to the least there is
}

PURR_TEST(navigation_paths_over_a_patchwork_of_areas_cost_no_more_than_going_straight)
{
    run(16);
    double walked = 0, straight = 0, cells = 0;
    int dearer = 0, wrong = 0, first = 0;
    const int count = purr_list_count(w.Fixture.spent) / 2;
    for (int i = 0; i < count; i++)
    {
        const float ours = *(const float *)purr_list_at(w.Fixture.spent, i * 2, sizeof(float));
        const float line = *(const float *)purr_list_at(w.Fixture.spent, i * 2 + 1, sizeof(float));
        walked += ours;
        straight += line;
        if (ours > line * 1.0001f) dearer++;
        const int its = *(const int32_t *)purr_list_at(w.Fixture.routes, i, sizeof(int32_t));
        const double cost = by_cells(&w.Fixture.all, first, its);
        if (fabs(cost - (double)ours) > cost * 0.0005 + 0.002 && wrong++ < 5) printf("    walk %d costs %.4f, and it says %.4f\n", i, cost, (double)ours);
        cells += cost;
        first += its;
    }
    uint64_t hash = hash_of(w.Fixture.all);
    printf("    %d walks cost %.1f (%.1f by the cells), straight there %.1f; %d dearer than straight, %d corners, hash %016llx\n", count, walked, cells, straight, dearer,
        purr_list_count(w.Fixture.all), (unsigned long long)hash);
    PURR_CHECK(count == 200 && dearer == 0 && wrong == 0 && !w.Fixture.hit && hash == 0x0dbc544fb725f4e9ull);
}

#endif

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
    uint64_t hash = hash_of(w.Fixture.all);
    printf("    %d triangles built in %.2f ms; 1,000 paths in %.2f ms (%.1f us a path), %d corners, hash %016llx\n",
        purr_list_count(w.Fixture.mesh.indices) / 3, build_ms, paths_ms, paths_ms, count, (unsigned long long)hash);
    // 0.08% longer in all than the shortest there are, worked out by hand from the pillars' corners
    PURR_CHECK(count == 3750 && hash == 0x54a415bb70e9b8a3ull);
}

// The search alone, as the package runs it (action 12), against the same A* written by hand in C over the same
// triangles, arrays and math: how much of a search is the generated code's own
typedef struct hand_search {
    int n;
    const int32_t *neighbors, *areas;
    const purr_float3 *vertices;
    const int32_t *indices;
    const purr_float3 *centers;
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

// Where the way through an edge is shortest, as the package's Crossing finds it
static purr_float3 hand_crossing(purr_float3 from, purr_float3 to, purr_float3 a, purr_float3 b)
{
    const purr_float3 along = purr_sub_f3(b, a), p = purr_sub_f3(from, a), q = purr_sub_f3(to, a);
    const float before = fabsf(along.x * p.z - along.z * p.x), after = fabsf(along.x * q.z - along.z * q.x);
    const float whole = (before + after) * (along.x * along.x + along.z * along.z);
    if (!(whole > 0)) return purr_f3((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, (a.z + b.z) * 0.5f);
    float at = ((along.x * p.x + along.z * p.z) * after + (along.x * q.x + along.z * q.z) * before) / whole;
    at = at < 0 ? 0 : at > 1 ? 1 : at;
    return purr_f3(a.x + along.x * at, a.y + along.y * at, a.z + along.z * at);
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
            const purr_float3 door = hand_crossing(s->at[t], to, s->vertices[s->indices[t * 3 + e]], s->vertices[s->indices[t * 3 + (e + 1) % 3]]);
            const float g = s->cost[t] + purr_distance_f3(s->at[t], door) * 1.0f;
            if (s->cost[next] >= 0 && g >= s->cost[next]) continue;
            s->cost[next] = g;
            s->came[next] = t;
            s->at[next] = door;
            int i = count++;
            s->heap[i] = next;
            s->keys[i] = g + purr_distance_f3(door, to);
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
    const purr_float3 *vertices = hand_copy(w.Fixture.mesh.vertices, sizeof(purr_float3));
    const int32_t *indices = hand_copy(w.Fixture.mesh.indices, sizeof(int32_t));
    hand_search s = {n, hand_copy(w.Fixture.mesh.neighbors, sizeof(int32_t)), hand_copy(w.Fixture.mesh.areas, sizeof(int32_t)),
        vertices, indices, hand_copy(w.Fixture.mesh.centers, sizeof(purr_float3)),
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

#ifndef NAVIGATION_CALLS // (the package as it was)
PURR_TEST(navigation_a_ray_through_a_corner_is_free_where_a_path_is)
{
    run(17); // one tile of nine left out: the same whichever way it's mirrored
    PURR_REQUIRE(purr_list_count(w.Fixture.ends) == 8 * 12 * 2);
    int free_ones = 0;
    for (int i = 0; i < 8 * 12; i++) {
        const int hit = *(const int32_t *)purr_list_at(w.Fixture.ends, i * 2, sizeof(int32_t));
        const int bent = *(const int32_t *)purr_list_at(w.Fixture.ends, i * 2 + 1, sizeof(int32_t));
        if (hit != bent) printf("    left out %d, way %d: the ray %s, the path %s\n", i / 12, i % 12, hit ? "stops" : "goes", bent ? "bends" : "goes straight");
        PURR_CHECK(hit == bent);
        free_ones += !hit;
    }
    PURR_CHECK(free_ones == 8 * 12 - 4); // all but the four into the tile that's left out
}
#endif

#ifndef NAVIGATION_CALLS
static uint32_t dice_state;
static float dice(float from, float to)
{
    dice_state = dice_state * 1664525u + 1013904223u;
    return from + (to - from) * (float)(dice_state >> 8) / 16777216.0f;
}

static int square(int x, int z)
{
    return x < 0 || z < 0 || x >= w.Squares.across || z >= w.Squares.along ? -1 : *(const int32_t *)purr_list_at(w.Squares.kinds, z * w.Squares.across + x, sizeof(int32_t));
}

static bool stands(int x, int z) { return square(x, z) >= 0 || square(x - 1, z) >= 0 || square(x, z - 1) >= 0 || square(x - 1, z - 1) >= 0; }

// The squares round a corner, by quarters, and whether two of them are joined round it
static int quarter(int x, int z, int k) { return square(x - (k == 1 || k == 2), z - (k >= 2)); }
static int toward(double x, double z) { return z > 0 ? (x > 0 ? 0 : 1) : (x > 0 ? 3 : 2); }
static bool joined(int x, int z, int from, int into)
{
    if (quarter(x, z, from) < 0 || quarter(x, z, into) < 0) return false;
    for (int turn = 1; turn < 4; turn += 2)
        for (int k = from; quarter(x, z, k) >= 0; k = (k + turn) % 4)
            if (k == into) return true;
    return false;
}

// What a walk between two corners of the squares costs, square by square, or -1 where something is in the way. Along the line between
// two of them it's what the cheaper costs
static double by_squares(const int *q)
{
    const int dx = q[2] - q[0], dz = q[3] - q[1];
    double at[64], cost = 0;
    int count = 0;
    at[count++] = 0, at[count++] = 1;
    for (int k = 0; k < 2; k++)
        for (int line = 0; line <= 12 && q[k + 2] != q[k]; line++) {
            const double s = (double)(line - q[k]) / (q[k + 2] - q[k]);
            if (s > 1e-9 && s < 1 - 1e-9) at[count++] = s;
        }
    for (int i = 1; i < count; i++)
        for (int j = i; j > 0 && at[j] < at[j - 1]; j--) { const double t = at[j]; at[j] = at[j - 1]; at[j - 1] = t; }
    for (int i = 1; i < count; i++) {
        if (at[i] - at[i - 1] < 1e-9) continue;
        const double cx = q[0] + dx * at[i - 1], cz = q[1] + dz * at[i - 1];
        if (i > 1 && fabs(cx - round(cx)) < 1e-6 && fabs(cz - round(cz)) < 1e-6) {
            bool on = false;
            for (int u = -1; u < 2; u += 2)
                for (int v = -1; v < 2; v += 2)
                    on = on || joined((int)round(cx), (int)round(cz), toward(-dx - u * 1e-3 * dz, -dz + u * 1e-3 * dx), toward(dx - v * 1e-3 * dz, dz + v * 1e-3 * dx));
            if (!on) return -1;
        }
        const double s = (at[i] + at[i - 1]) / 2;
        const int x = (int)floor(q[0] + dx * s), z = (int)floor(q[1] + dz * s);
        const int here = square(x, z), beside = !dx ? square(x - 1, z) : !dz ? square(x, z - 1) : here;
        const int kind = here < 0 ? beside : beside < 0 || here < beside ? here : beside;
        if (kind < 0) return -1;
        cost += (at[i] - at[i - 1]) * hypot(dx, dz) * (double)w.Squares.cell * (kind ? (double)w.Squares.price : 1);
    }
    return cost;
}

// Between the corners of squares, so along the lines between them and through their corners, where rounding puts a walk on either side:
// it costs what the squares do, once, and only stops where there's something in the way
PURR_TEST(navigation_a_walk_along_an_edge_costs_what_it_does)
{
    int many = 0, wrong = 0, stops = 0, blocked = 0;
    for (int map = 0; map < 600; map++) {
        memset(&w, 0, sizeof w);
        purr_world_init(&w, 1.0f / 60.0f);
        dice_state = 86028121u * (uint32_t)(map + 1);
        const float far = map % 6 == 5 ? 500 : 40;
        w.Squares.across = 1 + (int)dice(0, map % 3 ? 6 : 2), w.Squares.along = 1 + (int)dice(0, map % 3 ? 6 : 2);
        w.Squares.cell = dice(0.3f, 5), w.Squares.price = dice(1.5f, 6);
        w.Squares.low = (purr_float2){dice(-far, far), dice(-far, far)};
        const float dear = dice(0, 1), gone = dice(0, 1) < 0.5f ? 0 : dice(0, 0.4f);
        bool any = false;
        for (int k = 0; k < w.Squares.across * w.Squares.along; k++) {
            const int32_t kind = dice(0, 1) < gone ? -1 : dice(0, 1) < dear;
            *(int32_t *)purr_list_add(&w.Squares.kinds, sizeof kind, PURR_WHERE_Squares) = kind;
            any = any || kind >= 0;
        }
        static int walks[40][4];
        for (int k = 0; k < 40 && any; k++) {
            int *q = walks[k];
            do {
                for (int i = 0; i < 4; i++) q[i] = (int)dice(0, (float)((i % 2 ? w.Squares.along : w.Squares.across) + 1));
                const int how = (int)dice(0, 3); // a third of them along x, and a third along z
                if (how < 2) q[how + 2] = q[how];
            } while ((q[0] == q[2] && q[1] == q[3]) || !stands(q[0], q[1]) || !stands(q[2], q[3]));
            for (int e = 0; e < 2; e++)
                *(purr_float3 *)purr_list_add(e ? &w.Squares.to : &w.Squares.from, sizeof(purr_float3), PURR_WHERE_Squares) =
                    (purr_float3){w.Squares.low.x + w.Squares.cell * (float)q[e * 2], 0, w.Squares.low.y + w.Squares.cell * (float)q[e * 2 + 1]};
        }
        w.Fixture.action = 18;
        purr_world_tick(&w);
        for (int k = 0; k < 40 && any; k++) {
            const int *q = walks[k];
            const double cost = by_squares(q);
            const double said = (double)*(const float *)purr_list_at(w.Squares.spent, k, sizeof(float));
            const bool stop = *(const bool *)purr_list_at(w.Squares.stops, k, sizeof(bool));
            many++, blocked += cost < 0;
            const bool bad = cost >= 0 && !stop && fabs(said - cost) > cost * 0.005 + 0.003;
            if ((bad || stop != (cost < 0)) && wrong + stops < 5)
                printf("    map %d, squares of %g: from (%d %d) to (%d %d) costs %.3f, and it says %.3f%s\n", map, (double)w.Squares.cell, q[0], q[1], q[2], q[3], cost, said, stop ? " and stops" : "");
            wrong += bad, stops += stop != (cost < 0);
        }
        purr_world_free(&w);
    }
    printf("    %d walks, %d of them with something in the way: %d cost something else, %d stop where they don't or go on\n", many, blocked, wrong, stops);
    PURR_CHECK(many > 20000 && blocked > 1000 && wrong == 0 && stops == 0);
}
#endif

PURR_TEST(navigation_a_broken_mesh_finds_nothing)
{
    run(9);
    PURR_CHECK(!w.Fixture.built && w.Fixture.status == Navigation_PathStatus_Invalid && corners() == 0);
}
