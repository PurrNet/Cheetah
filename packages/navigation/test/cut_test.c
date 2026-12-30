#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cut.h"
#include "purr_test.h"

// Holes in a NavMesh: what's cut is looked at from outside, as triangles, against the ground and the outlines (cut.purr makes both)

static purr_world w;

enum { CORRIDOR, FLOOR, GRID, HILLS, SLIVERS, BAKED_GRID, BAKED_TILES, BAKED_APART, BAKED_TOLL, BAKED_TURNED, BAKED_REGIONS, BAKED_DECK, BAKED_SLANT, FAR_OFF, STAIRS, GROUNDS };
enum { CRATES, SHAPES, ALIGNED, NASTY, AREAS, KINDS };
enum { WHY = 1000 }; // What is wrong first, in characters
static const char *const ground_names[] = {"corridor", "floor", "grid", "hills", "slivers", "baked grid", "baked tiles", "baked apart", "baked toll", "baked turned", "baked regions", "baked deck", "baked slant", "far off", "stairs"};
static const char *const kind_names[] = {"crates", "shapes", "aligned", "nasty", "areas"};

static void act(int action)
{
    w.Level.action = action;
    purr_world_tick(&w);
}

static void ground(int kind, int holes_kind, int seed, int count)
{
    purr_world_free(&w);
    memset(&w, 0, sizeof w);
    purr_world_init(&w, 1.0f / 60.0f);
    w.Level.kind = kind;
    w.Level.holesKind = holes_kind;
    w.Level.seed = seed;
    w.Level.count = count;
    act(1);
}

static int count_of(purr_list l) { return purr_list_count(l); }
static int int_at(purr_list l, int i) { return *(const int32_t *)purr_list_at(l, i, sizeof(int32_t)); }
static purr_float3 float3_at(purr_list l, int i) { return *(const purr_float3 *)purr_list_at(l, i, sizeof(purr_float3)); }
static purr_float2 float2_at(purr_list l, int i) { return *(const purr_float2 *)purr_list_at(l, i, sizeof(purr_float2)); }
static Navigation_Hole hole_at(purr_list l, int i) { return *(const Navigation_Hole *)purr_list_at(l, i, sizeof(Navigation_Hole)); }
static purr_float3 corner(const Navigation_NavMesh *m, int t, int k) { return float3_at(m->vertices, int_at(m->indices, t * 3 + k % 3)); }
static int area_at(const Navigation_NavMesh *m, int t) { return count_of(m->areas) ? int_at(m->areas, t) : 0; }
static bool same_place(purr_float3 a, purr_float3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

// Twice a triangle's area seen from above, above 0 for one that faces up
static double size_of(purr_float3 a, purr_float3 b, purr_float3 c)
{
    return ((double)b.z - a.z) * ((double)c.x - a.x) - ((double)b.x - a.x) * ((double)c.z - a.z);
}

static bool same_list(purr_list a, purr_list b, int size)
{
    if (count_of(a) != count_of(b)) return false;
    for (int i = 0; i < count_of(a); i++)
        if (memcmp(purr_list_at(a, i, (uint32_t)size), purr_list_at(b, i, (uint32_t)size), (size_t)size) != 0) return false;
    return true;
}

// Whether two are the same in everything, which names the first list that isn't
static const char *unlike(const Navigation_CutGround *a, const Navigation_CutGround *b)
{
    if (!same_list(a->rooms, b->rooms, 4)) return "rooms";
    if (!same_list(a->used, b->used, 4)) return "used";
    if (!same_list(a->whole, b->whole, 4)) return "whole";
    if (!same_list(a->mesh.areas, b->mesh.areas, 4)) return "areas";
    if (!same_list(a->mesh.vertices, b->mesh.vertices, 12)) return "vertices";
    if (!same_list(a->mesh.indices, b->mesh.indices, 4)) return "indices";
    if (!same_list(a->rims, b->rims, 4)) return "rims";
    if (!same_list(a->mesh.neighbors, b->mesh.neighbors, 4)) return "neighbors";
    if (!same_list(a->mesh.centers, b->mesh.centers, 12)) return "centers";
    if (!same_list(a->bounds, b->bounds, 16)) return "bounds";
    if (!same_list(a->mesh.bucketStart, b->mesh.bucketStart, 4) || !same_list(a->mesh.bucketItems, b->mesh.bucketItems, 4)) return "buckets";
    if (!same_list(a->mesh.rimStart, b->mesh.rimStart, 4) || !same_list(a->mesh.rimItems, b->mesh.rimItems, 4)) return "edges' buckets";
    if (a->apart != b->apart || a->triangles != b->triangles || a->vertices != b->vertices) return "sizes";
    return NULL;
}

static double tolerance(const Navigation_NavMesh *m)
{
    const double x = fmax(fabs(m->gridX), fabs(m->gridX + m->gridCols * m->gridCell));
    const double z = fmax(fabs(m->gridZ), fabs(m->gridZ + m->gridRows * m->gridCell));
    return fmax(0.0005, fmax(x, z) * 2.5e-7);
}

static bool is_cut(const Navigation_CutGround *c, int t) { return area_at(&c->mesh, t) == -1000; }

// The pieces that are left of a triangle, or itself: one cut into parts has them in its neighbours, and those may be cut again
static int parts[1 << 20];
static int part_count;
static void gather(const Navigation_CutGround *c, int t)
{
    if (!is_cut(c, t)) { if (part_count < 1 << 20) parts[part_count++] = t; return; }
    const int first = int_at(c->mesh.neighbors, t * 3), count = int_at(c->mesh.neighbors, t * 3 + 1);
    for (int i = 0; i < count; i++) gather(c, first + i);
}
static int parts_of(const Navigation_CutGround *c, int t) { part_count = 0; gather(c, t); return part_count; }
static int whole_of(const Navigation_CutGround *c, int t) { return t < c->triangles ? t : int_at(c->whole, t - c->triangles) - 1; }

// Every edge has one neighbour that points back and has the same two ends, wherever the ground's own do
static int joined(const Navigation_NavMesh *g, const Navigation_CutGround *c, char *why)
{
    const int n = c->triangles;
    const int all = count_of(c->mesh.indices) / 3;
    int wrong = 0, reached = 0;
    for (int whole = 0; whole < n; whole++) {
        bool own = false; // (as Build leaves one that's nothing but a line)
        for (int e = 0; e < 3; e++) own |= int_at(g->neighbors, whole * 3 + e) == whole;
        parts_of(c, whole);
        for (int i = 0; i < part_count; i++) {
            const int t = parts[i];
            reached += t >= n;
            if (whole_of(c, t) != whole && !wrong++) snprintf(why, WHY, "%d isn't a piece of %d", t, whole);
            if (area_at(&c->mesh, t) < 0 && (t >= n || area_at(g, t) >= 0) && !wrong++) snprintf(why, WHY, "%d, a piece of %d, is no ground", t, whole);
            for (int e = 0; e < 3 && !own; e++) {
                const int u = int_at(c->mesh.neighbors, t * 3 + e);
                const purr_float3 a = corner(&c->mesh, t, e), b = corner(&c->mesh, t, e + 1);
                if (u < 0) continue;
                if (u >= all || is_cut(c, u) || whole_of(c, u) < 0) { if (!wrong++) snprintf(why, WHY, "%d's neighbour %d isn't there", t, u); continue; }
                int back = -1;
                for (int k = 0; k < 3; k++) if (int_at(c->mesh.neighbors, u * 3 + k) == t && (back < 0 || same_place(corner(&c->mesh, u, k), b))) back = k;
                if (back < 0) { if (!wrong++) snprintf(why, WHY, "%d's neighbour %d doesn't point back", t, u); continue; }
                if (same_place(corner(&c->mesh, u, back), b) && same_place(corner(&c->mesh, u, back + 1), a)) continue;
                // (Only the ground's that meet over a gap or a step)
                const int its = whole_of(c, u);
                bool gap = false;
                for (int k = 0; k < 3 && whole != its; k++)
                    if (int_at(g->neighbors, whole * 3 + k) == its)
                        for (int l = 0; l < 3; l++)
                            if (int_at(g->neighbors, its * 3 + l) == whole) gap |= !(same_place(corner(g, whole, k), corner(g, its, l + 1)) && same_place(corner(g, whole, k + 1), corner(g, its, l)));
                if (!gap && !wrong++) snprintf(why, WHY, "%d and %d don't meet: (%.7g %.7g %.7g) (%.7g %.7g %.7g) and (%.7g %.7g %.7g) (%.7g %.7g %.7g)", t, u, a.x, a.y, a.z, b.x, b.y, b.z, corner(&c->mesh, u, back + 1).x, corner(&c->mesh, u, back + 1).y,
                                                      corner(&c->mesh, u, back + 1).z, corner(&c->mesh, u, back).x, corner(&c->mesh, u, back).y, corner(&c->mesh, u, back).z);
            }
        }
    }
    // (Those there are, are pieces of something)
    for (int t = n; t < all; t++) if (int_at(c->whole, t - n) > 0 && !is_cut(c, t)) reached--;
    if (reached != 0 && !wrong++) snprintf(why, WHY, "%d pieces that nothing leads to", -reached);
    // An edge with none: another triangle's has the same ends only where the ground was open too
    for (int t = 0; t < n; t++) {
        for (int e = 0; e < 3; e++) {
            const int u = int_at(g->neighbors, t * 3 + e);
            if (u <= t || is_cut(c, t) || is_cut(c, u)) continue;
            if (int_at(c->mesh.neighbors, t * 3 + e) != u && !wrong++) snprintf(why, WHY, "%d and %d, both whole, are no neighbours", t, u);
        }
    }
    return wrong;
}

typedef struct outline { double p[64][2]; int count; double low, high; int area; bool none; } outline;
static outline outlines[256];
static int outline_count;

static void read_outlines(purr_list holes)
{
    outline_count = count_of(holes);
    for (int h = 0; h < outline_count && h < 256; h++) {
        const Navigation_Hole hole = hole_at(holes, h);
        outline *o = &outlines[h];
        o->count = count_of(hole.outline) < 64 ? count_of(hole.outline) : 64;
        o->low = hole.low; o->high = hole.high; o->area = hole.area >= 0 && hole.area < 32 ? hole.area : -1;
        o->none = o->count < 3 || !(hole.low <= hole.high) || !isfinite(hole.low) || !isfinite(hole.high);
        for (int i = 0; i < o->count; i++) {
            const purr_float2 p = float2_at(hole.outline, i);
            if (!isfinite(p.x) || !isfinite(p.y)) o->none = true;
            o->p[i][0] = p.x; o->p[i][1] = p.y;
        }
    }
}

// How often an outline goes round a point, and how near its nearest edge is
static int goes_round(const outline *o, double x, double z, double *least)
{
    int times = 0;
    for (int i = 0; i < o->count; i++) {
        const double *a = o->p[i], *b = o->p[(i + 1) % o->count];
        const double ax = a[0] - x, az = a[1] - z, bx = b[0] - x, bz = b[1] - z;
        const double turn = ax * bz - az * bx;
        if (az <= 0 && bz > 0 && turn > 0) times++;
        else if (az > 0 && bz <= 0 && turn < 0) times--;
        const double wx = bx - ax, wz = bz - az, whole = wx * wx + wz * wz;
        double at = whole > 0 ? -(ax * wx + az * wz) / whole : 0;
        at = at < 0 ? 0 : at > 1 ? 1 : at;
        const double far = hypot(ax + wx * at, az + wz * at);
        if (far < *least) *least = far;
    }
    return times;
}

// What's at a point of the ground: -1 for nothing. `least`: how near that is to being something else
static int kind_at(int own, double x, double y, double z, double slope, double *least)
{
    int found = own;
    bool hole = false;
    for (int h = 0; h < outline_count; h++) {
        const outline *o = &outlines[h];
        if (o->none) continue;
        if (slope > 0) {
            *least = fmin(*least, fabs(y - o->low) / slope);
            *least = fmin(*least, fabs(y - o->high) / slope);
        }
        const int times = goes_round(o, x, z, least);
        if (times == 0 || y < o->low || y > o->high) continue;
        if (o->area < 0) hole = true;
        else found = o->area;
    }
    return hole ? -1 : found;
}

static uint64_t dice_state = 1;
static double dice(void)
{
    dice_state = dice_state * 6364136223846793005ull + 1442695040888963407ull;
    return (double)(dice_state >> 11) / 9007199254740992.0;
}

// Points all over the triangles that were cut are ground, or none, as the outlines say. `room`: how near one may be to an outline's
// edge and be left out
static int as_said(const Navigation_NavMesh *g, const Navigation_CutGround *c, int samples, double room, char *why)
{
    const int n = c->triangles;
    int wrong = 0;
    for (int t = 0; t < n; t++) {
        const purr_float3 a = corner(g, t, 0), b = corner(g, t, 1), d = corner(g, t, 2);
        const double size = size_of(a, b, d);
        const int own = area_at(g, t);
        const int now = area_at(&c->mesh, t);
        // How steep it is
        const double ux = (double)b.x - a.x, uy = (double)b.y - a.y, uz = (double)b.z - a.z, vx = (double)d.x - a.x, vy = (double)d.y - a.y, vz = (double)d.z - a.z;
        const double nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
        const double slope = ny != 0 ? hypot(nx, nz) / fabs(ny) : 0;
        const int pieces = parts_of(c, t);
        double sum = 0;
        for (int i = 0; i < pieces && now == -1000; i++) {
            const int p = parts[i];
            const double s = size_of(corner(&c->mesh, p, 0), corner(&c->mesh, p, 1), corner(&c->mesh, p, 2));
            const double thin = -1e-3 * (1 + fabs(size));
            if (s < thin && !wrong++) snprintf(why, WHY, "piece %d of %d faces down: %g", p, t, s);
            sum += s;
        }
        if (sum > size * 1.0001 + 1e-3 && !wrong++) snprintf(why, WHY, "the pieces of %d are more than it: %g of %g", t, sum, size);
        for (int i = 0; i < samples; i++) {
            double u = dice(), v = dice();
            if (u + v > 1) { u = 1 - u; v = 1 - v; }
            const double x = a.x + ux * u + vx * v, y = a.y + uy * u + vy * v, z = a.z + uz * u + vz * v;
            // (By its edges too: a sliver may be nothing but that)
            double least = 1e30;
            for (int k = 0; k < 3; k++) {
                const purr_float3 e = corner(g, t, k), f = corner(g, t, k + 1);
                least = fmin(least, fabs(((double)f.z - e.z) * (x - e.x) - ((double)f.x - e.x) * (z - e.z)) / (hypot((double)f.x - e.x, (double)f.z - e.z) + 1e-30));
            }
            if (least < room) continue;
            const int want = kind_at(own, x, y, z, slope, &least);
            if (least < room) continue;
            int found = now == -1000 ? -1 : now;
            double off = 0;
            for (int j = 0; j < pieces && now == -1000; j++) {
                const int p = parts[j];
                const purr_float3 q[3] = {corner(&c->mesh, p, 0), corner(&c->mesh, p, 1), corner(&c->mesh, p, 2)};
                bool in = true;
                double s = size_of(q[0], q[1], q[2]);
                double h[3];
                for (int k = 0; k < 3 && in; k++) {
                    const purr_float3 e = q[k], f = q[(k + 1) % 3];
                    h[k] = (f.z - (double)e.z) * (x - e.x) - (f.x - (double)e.x) * (z - e.z);
                    in = h[k] >= 0;
                }
                if (!in || s <= 0) continue;
                found = area_at(&c->mesh, p);
                off = (h[1] * q[0].y + h[2] * q[1].y + h[0] * q[2].y) / s - y;
                break;
            }
            if (found != want) { if (!wrong++) snprintf(why, WHY, "at (%.7g %.7g %.7g) in %d there's %d, not %d (%.3g off)", x, y, z, t, found, want, least); }
            else if (fabs(off) > 0.01 * (1 + slope) && !wrong++) snprintf(why, WHY, "at (%.7g %.7g %.7g) in %d it's %.3g off in height", x, y, z, t, off);
        }
    }
    return wrong;
}

// The ground's area, by what it is: 0 for none, 1 and on for its areas
static void areas_of(const Navigation_NavMesh *m, double *all)
{
    memset(all, 0, sizeof(double) * 34);
    for (int t = 0; t < count_of(m->indices) / 3; t++) {
        const int area = area_at(m, t);
        if (area >= 0) all[area + 1] += size_of(corner(m, t, 0), corner(m, t, 1), corner(m, t, 2)) / 2;
    }
}

// ---------------------------------------------------------------- walking it

static double across(purr_float3 a, purr_float3 b) { return hypot((double)b.x - a.x, (double)b.z - a.z); }

// Whether a straight way goes through the inside of an outline with no hollows
static bool through(const outline *o, const double *a, const double *b)
{
    const double room = 2e-5 + 2.5e-7 * fmax(fabs(a[0]), fabs(a[1])); // (what a float is off by there)
    double from = 0, to = 1, turn = 0;
    for (int i = 0; i < o->count; i++) {
        const double *p = o->p[i], *q = o->p[(i + 1) % o->count], *r = o->p[(i + 2) % o->count];
        turn += (q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0]);
    }
    for (int i = 0; i < o->count; i++) {
        const double *p = o->p[i], *q = o->p[(i + 1) % o->count];
        const double wx = q[0] - p[0], wz = q[1] - p[1], sign = (turn < 0 ? -1 : 1) / hypot(wx, wz);
        const double to_a = ((a[1] - p[1]) * wx - (a[0] - p[0]) * wz) * sign - room, to_b = ((b[1] - p[1]) * wx - (b[0] - p[0]) * wz) * sign - room;
        if (to_a <= 0 && to_b <= 0) return false;
        if (to_a < 0) from = fmax(from, to_a / (to_a - to_b));
        else if (to_b < 0) to = fmin(to, to_a / (to_a - to_b));
    }
    return to - from > 1e-9;
}

// How long the shortest way there is round the outlines, from corner to corner, on a floor from (x0, z0) to (x1, z1). -1 for none
static double shortest(purr_float3 a, purr_float3 b, double x0, double z0, double x1, double z1)
{
    static double at[1100][2], cost[1100];
    static bool done[1100];
    int count = 2;
    at[0][0] = a.x; at[0][1] = a.z; at[1][0] = b.x; at[1][1] = b.z;
    for (int h = 0; h < outline_count; h++)
        for (int i = 0; i < outlines[h].count && count < 1100; i++) {
            const double *p = outlines[h].p[i];
            if (p[0] < x0 || p[0] > x1 || p[1] < z0 || p[1] > z1) continue;
            at[count][0] = p[0]; at[count++][1] = p[1];
        }
    for (int i = 0; i < count; i++) { cost[i] = i ? 1e30 : 0; done[i] = false; }
    while (true) {
        int best = -1;
        double least = 1e29;
        for (int i = 0; i < count; i++) {
            const double all = cost[i] + hypot(at[i][0] - at[1][0], at[i][1] - at[1][1]);
            if (!done[i] && all < least) { best = i; least = all; }
        }
        if (best < 0) return -1;
        if (best == 1) return cost[1];
        done[best] = true;
        for (int i = 1; i < count; i++) {
            const double all = cost[best] + hypot(at[i][0] - at[best][0], at[i][1] - at[best][1]);
            if (done[i] || all >= cost[i]) continue;
            bool clear = true;
            for (int h = 0; h < outline_count && clear; h++) clear = outlines[h].none || !through(&outlines[h], at[best], at[i]);
            if (clear) cost[i] = all;
        }
    }
}

static purr_float3 somewhere(void)
{
    const purr_float4 b = w.Map.bounds;
    return (purr_float3){(float)(b.x + (b.z - b.x) * dice()), 0, (float)(b.y + (b.w - b.y) * dice())};
}

// ---------------------------------------------------------------- the area it should have

static int by_size(const void *a, const void *b)
{
    const double d = *(const double *)a - *(const double *)b;
    return d < 0 ? -1 : d > 0;
}

// The areas of a flat floor from (x0, z0) to (x1, z1) with the outlines in it, as `areas_of` has them: what's between each two of the
// places along x where something begins, ends or crosses, whose sides are straight there
static void areas_said(double x0, double z0, double x1, double z1, double *all)
{
    static double at[60000], cross[4000];
    static double lines[4000][4];
    int count = 0, many = 0;
    for (int h = 0; h < outline_count; h++)
        for (int i = 0; i < outlines[h].count && !outlines[h].none; i++) {
            const double *p = outlines[h].p[i], *q = outlines[h].p[(i + 1) % outlines[h].count];
            if (p[0] == q[0] && p[1] == q[1]) continue;
            lines[many][0] = p[0]; lines[many][1] = p[1]; lines[many][2] = q[0]; lines[many++][3] = q[1];
        }
    const double floor[2][4] = {{x0, z0, x1, z0}, {x0, z1, x1, z1}};
    memcpy(lines[many++], floor[0], sizeof floor[0]);
    memcpy(lines[many++], floor[1], sizeof floor[1]);
    for (int i = 0; i < many; i++) {
        at[count++] = lines[i][0];
        at[count++] = lines[i][2];
        for (int j = i + 1; j < many && count < 59990; j++) {
            const double rx = lines[i][2] - lines[i][0], rz = lines[i][3] - lines[i][1], sx = lines[j][2] - lines[j][0], sz = lines[j][3] - lines[j][1];
            const double d = rx * sz - rz * sx, wx = lines[j][0] - lines[i][0], wz = lines[j][1] - lines[i][1];
            const double t = d != 0 ? (wx * sz - wz * sx) / d : -1, u = d != 0 ? (wx * rz - wz * rx) / d : -1;
            if (t > 0 && t < 1 && u > 0 && u < 1) at[count++] = lines[i][0] + rx * t;
        }
    }
    qsort(at, (size_t)count, sizeof at[0], by_size);
    memset(all, 0, sizeof(double) * 34);
    for (int i = 1; i < count; i++) {
        const double from = fmax(at[i - 1], x0), to = fmin(at[i], x1), x = (from + to) / 2;
        if (!(to > from)) continue;
        int n = 0;
        for (int j = 0; j < many; j++)
            if ((lines[j][0] < x) != (lines[j][2] < x)) cross[n++] = fmin(fmax(lines[j][1] + (lines[j][3] - lines[j][1]) * (x - lines[j][0]) / (lines[j][2] - lines[j][0]), z0), z1);
        qsort(cross, (size_t)n, sizeof cross[0], by_size);
        for (int j = 1; j < n; j++) {
            if (cross[j] - cross[j - 1] < 1e-12) continue;
            double least = 1e30;
            const int kind = kind_at(0, x, 0, (cross[j] + cross[j - 1]) / 2, 0, &least);
            if (kind >= 0) all[kind + 1] += (cross[j] - cross[j - 1]) * (to - from);
        }
    }
}

// The free ground is the ground less the holes, to a part in 10,000 of it, and so is each area's. For a flat floor with straight sides
static bool areas_right(void)
{
    double are[34], said[34];
    const purr_float4 b = w.Map.bounds;
    read_outlines(w.Map.holes);
    areas_of(&w.Level.cut.mesh, are);
    areas_said(b.x, b.y, b.z, b.w, said);
    const double floor = ((double)b.z - b.x) * ((double)b.w - b.y);
    for (int i = 0; i < 34; i++)
        if (fabs(are[i] - said[i]) > floor * 1e-4) {
            printf("    area %d is %.6f of %.6f, not %.6f\n", i - 1, are[i], floor, said[i]);
            return false;
        }
    return true;
}

// Everything that's to be so of every cut
static bool sound(const char *what)
{
    static char why[WHY];
    why[0] = 0;
    int wrong = joined(&w.Map.ground, &w.Level.cut, why);
    if (!wrong) {
        read_outlines(w.Map.holes);
        wrong = as_said(&w.Map.ground, &w.Level.cut, count_of(w.Map.ground.indices) > 10000 ? 1 : 20, tolerance(&w.Map.ground) * 8, why);
    }
    if (wrong) printf("    %s: %s\n", what, why);
    return !wrong;
}

static void hole(int count, const double (*p)[2], int area)
{
    for (int i = 0; i < count; i++) w.Level.given.at[i] = (purr_float2){(float)p[i][0], (float)p[i][1]};
    w.Level.corners = count;
    w.Level.area = area;
    act(16);
}

static void crate(double x, double z, double half_x, double half_z, double turn, int area)
{
    const double cx = cos(turn), cz = sin(turn);
    const double p[4][2] = {{x - cx * half_x + cz * half_z, z - cz * half_x - cx * half_z}, {x + cx * half_x + cz * half_z, z + cz * half_x - cx * half_z},
                            {x + cx * half_x - cz * half_z, z + cz * half_x + cx * half_z}, {x - cx * half_x - cz * half_z, z - cz * half_x + cx * half_z}};
    hole(4, p, area);
}

static int pieces_of(void)
{
    int count = 0;
    for (int i = 0; i < count_of(w.Level.cut.whole); i++) count += int_at(w.Level.cut.whole, i) > 0;
    return count;
}

// ---------------------------------------------------------------- the tests

// However it came to be, a cut is what its ground and its holes make: many changes one after another against all of it at once
PURR_TEST(cut_same_from_anything)
{
    for (int g = 0; g < GROUNDS; g++) {
        for (int k = 0; k < KINDS; k++) {
            for (int seed = 1; seed <= (g == GRID ? 1 : 3); seed++) {
                ground(g, k, seed, seed == 3 ? 30 : 6);
                w.Level.changes = 2;
                for (int round = 0; round < 5; round++) {
                    char what[100];
                    snprintf(what, sizeof what, "%s, %s, seed %d, round %d", ground_names[g], kind_names[k], seed, round);
                    if (round) {
                        w.Level.seed = seed * 1000 + round;
                        act(4);
                    }
                    act(2);
                    act(3);
                    const char *other = unlike(&w.Level.cut, &w.Level.fresh);
                    if (other) printf("    %s: other %s\n", what, other);
                    PURR_REQUIRE(!other);
                    PURR_REQUIRE(sound(what));
                }
            }
        }
    }
}

static uint64_t hash_of(uint64_t hash, purr_list l, int words)
{
    hash = (hash ^ (uint32_t)count_of(l)) * UINT64_C(0x100000001b3);
    for (int i = 0; i < count_of(l); i++) {
        uint32_t bits[4];
        memcpy(bits, purr_list_at(l, i, (uint32_t)words * 4), (size_t)words * 4);
        for (int k = 0; k < words; k++) hash = (hash ^ bits[k]) * UINT64_C(0x100000001b3);
    }
    return hash;
}

// What's cut, to the bit, on every platform: a match goes apart where two of them cut differently. The hash is updated only when the
// cutter is changed on purpose, never to have a platform pass
PURR_TEST(cut_same_everywhere)
{
    uint64_t hash = UINT64_C(0xcbf29ce484222325), edges = hash;
    int halved = 0, pieces = 0;
    for (int g = 0; g < GROUNDS; g++) {
        if (g == GRID) continue; // (20,000 triangles, and nothing in them that the others don't have)
        for (int k = 0; k < KINDS; k++) {
            ground(g, k, 7, k == NASTY ? 8 : 36); // (many of those are nothing but one huge hole)
            w.Level.changes = 6;
            w.Level.by = 0.15f;
            for (int round = 0; round < 3; round++) {
                w.Level.seed = 7000 + round;
                if (round) act(round == 1 ? 18 : 4); // all are made wider, and then some move, come and go
                act(2);
                const Navigation_CutGround *c = &w.Level.cut;
                const Navigation_NavMesh *m = &c->mesh;
                const purr_list lists[] = {m->indices, m->neighbors, m->areas, m->bucketStart, m->bucketItems, m->costs, m->entering, c->rooms, c->used, c->whole};
                for (int i = 0; i < (int)(sizeof lists / sizeof lists[0]); i++) hash = hash_of(hash, lists[i], 1);
                edges = hash_of(hash_of(edges, m->rimStart, 1), m->rimItems, 1);
                hash = hash_of(hash, m->vertices, 3);
                hash = hash_of(hash, m->centers, 3);
                hash = hash_of(hash, c->rims, 3);
                hash = hash_of(hash, c->bounds, 4);
                for (int h = 0; h < count_of(c->holes); h++) {
                    const Navigation_Hole one = hole_at(c->holes, h);
                    uint32_t bits[3];
                    memcpy(bits, &one.low, 4);
                    memcpy(bits + 1, &one.high, 4);
                    memcpy(bits + 2, &one.area, 4);
                    for (int i = 0; i < 3; i++) hash = (hash ^ bits[i]) * UINT64_C(0x100000001b3);
                    hash = hash_of(hash, one.outline, 2);
                }
                pieces += pieces_of();
                for (int t = 0; t < count_of(m->indices) / 3; t++) halved += is_cut(c, t) && int_at(m->neighbors, t * 3 + 2) > 0;
            }
        }
    }
    PURR_CHECK(pieces > 1000 && halved > 100);
    if (hash != UINT64_C(0xa6c165659352e37a)) printf("    it's cut as 0x%016llx\n", (unsigned long long)hash);
    PURR_CHECK(hash == UINT64_C(0xa6c165659352e37a));
    if (edges != UINT64_C(0x9c8d1ac794902865)) printf("    its edges are 0x%016llx\n", (unsigned long long)edges);
    PURR_CHECK(edges == UINT64_C(0x9c8d1ac794902865));
}

// Once the last hole is gone the ground is as it was
PURR_TEST(cut_nothing_left_of_it)
{
    for (int g = 0; g < GROUNDS; g++) {
        ground(g, SHAPES, 5, 12);
        act(2);
        act(19);
        act(2);
        act(3);
        PURR_CHECK(!unlike(&w.Level.cut, &w.Level.fresh));
        PURR_CHECK(pieces_of() == 0);
        const Navigation_NavMesh *m = &w.Level.cut.mesh, *of = &w.Map.ground;
        PURR_CHECK(count_of(m->indices) == count_of(of->indices) && same_list(m->indices, of->indices, 4) && same_list(m->vertices, of->vertices, 12));
        for (int t = 0; t < count_of(of->indices) / 3; t++) PURR_REQUIRE(area_at(m, t) == area_at(of, t));
        for (int i = 0; i < count_of(of->indices) && !w.Level.cut.apart; i++) PURR_REQUIRE(int_at(m->neighbors, i) == int_at(of->neighbors, i));
    }
}

PURR_TEST(cut_areas_to_a_ten_thousandth)
{
    const int grounds[] = {CORRIDOR, FLOOR, GRID, FAR_OFF};
    for (int i = 0; i < 4; i++)
        for (int k = 0; k < KINDS; k++)
            for (int seed = 1; seed <= (grounds[i] == GRID ? 1 : 6); seed++) {
                ground(grounds[i], k, seed, seed % 2 ? 8 : k == NASTY ? 16 : 40);
                act(2);
                const bool right = areas_right();
                if (!right) printf("    %s, %s, seed %d\n", ground_names[grounds[i]], kind_names[k], seed);
                PURR_CHECK(right);
            }
}

static bool cut_as(double area, int first, const char *what)
{
    double all[34], floor = 0;
    act(2);
    if (!sound(what) || !areas_right()) return false;
    areas_of(&w.Level.cut.mesh, all);
    for (int i = 0; i < 34; i++) floor += all[i];
    if (fabs(floor - (1600 - area)) > 0.01) printf("    %s: %.5f is gone, not %.5f\n", what, 1600 - floor, area);
    if (first >= 0 && pieces_of() != first) printf("    %s: %d pieces\n", what, pieces_of());
    return fabs(floor - (1600 - area)) <= 0.01 && (first < 0 || pieces_of() == first);
}

PURR_TEST(cut_outlines)
{
    const double nan = NAN, inf = INFINITY;
    ground(FLOOR, CRATES, 1, 0);
    crate(10, 5, 1, 1, 0, -1);
    PURR_CHECK(cut_as(4, -1, "in one triangle"));
    crate(11, 6, 1, 1, 0, -1);
    PURR_CHECK(cut_as(7, -1, "over another"));
    crate(12.5, 6, 0.5, 1, 0, -1);
    PURR_CHECK(cut_as(9, -1, "side by side"));
    crate(10, 5, 0.2, 0.2, 0.7, -1);
    PURR_CHECK(cut_as(9, -1, "inside another"));
    crate(20, 20, 1, 1, 0.3, -1);
    PURR_CHECK(cut_as(13, -1, "over the line between two"));
    crate(40, 30, 1, 1, 0, -1);
    PURR_CHECK(cut_as(15, -1, "half over the edge"));
    crate(45, 30, 1, 1, 0, -1);
    PURR_CHECK(cut_as(15, -1, "beside the ground"));
    act(19);
    PURR_CHECK(cut_as(0, 0, "none"));

    const double along[4][2] = {{10, 30}, {20, 20}, {15, 15}, {5, 25}};
    hole(4, along, -1); // (the floor's triangles meet along x + z = 40)
    PURR_CHECK(cut_as(100, -1, "a side along an edge, and one off it"));
    act(19);
    const double corners[4][2] = {{0, 0}, {40, 0}, {40, 40}, {0, 40}};
    hole(4, corners, -1);
    PURR_CHECK(cut_as(1600, 0, "all of it"));
    act(19);
    hole(3, corners, -1);
    PURR_CHECK(cut_as(800, -1, "corners on corners"));
    act(19);
    const double hollow[8][2] = {{2, 2}, {8, 2}, {8, 8}, {2, 8}, {2, 6}, {6, 6}, {6, 4}, {2, 4}};
    hole(8, hollow, -1);
    PURR_CHECK(cut_as(28, -1, "a hollow one"));
    const double other_way[4][2] = {{12, 2}, {12, 4}, {14, 4}, {14, 2}};
    hole(4, other_way, -1);
    PURR_CHECK(cut_as(32, -1, "the other way round"));
    const double itself[4][2] = {{20, 2}, {22, 4}, {22, 2}, {20, 4}};
    hole(4, itself, -1);
    PURR_CHECK(cut_as(34, -1, "over itself"));
    const double ring[10][2] = {{2, 30}, {8, 30}, {8, 36}, {2, 36}, {2, 30}, {4, 32}, {4, 34}, {6, 34}, {6, 32}, {4, 32}};
    hole(10, ring, -1);
    PURR_CHECK(cut_as(66, -1, "a ring"));

    // Outlines as thin as a line that go through each other by a corner: one that was lost there had all beside it gone
    ground(CORRIDOR, CRATES, 1, 0);
    const double there[4][2] = {{20, 4.62747565e-08}, {-1.14322605e-08, 0.488943964}, {19.9990883, 0.000108181244}, {5.32537626e-07, 0.551531672}};
    const double three[3][2] = {{2.15006399, 0.286011159}, {3.83801484, -0.786752582}, {3.22282791, 1.97396183}};
    const double back[4][2] = {{-1.51209656e-06, 1.86090648}, {-6.49035746e-06, 1.80988228}, {20, 1.37616667e-07}, {12.9905767, 0.701969326}};
    hole(4, there, -1);
    hole(3, three, 2);
    hole(4, back, -1);
    act(2);
    PURR_CHECK(sound("thin ones") && areas_right());

    // A corner that's by two edges at once, where a triangle of the ground is thinner than a millimetre: all of it under the crate stayed
    ground(SLIVERS, CRATES, 204324, 0);
    const double by_two[4][2] = {{28.4581223, 0}, {35.5726547, 0}, {35.5726547, 3.55726528}, {28.4581223, 3.55726528}};
    hole(4, by_two, -1);
    act(2);
    PURR_CHECK(sound("by two edges"));
    int under = 0;
    for (int t = 0; t < count_of(w.Level.cut.mesh.indices) / 3; t++) {
        if (area_at(&w.Level.cut.mesh, t) < 0) continue;
        const purr_float3 a = corner(&w.Level.cut.mesh, t, 0), b = corner(&w.Level.cut.mesh, t, 1), c = corner(&w.Level.cut.mesh, t, 2);
        const double x = ((double)a.x + b.x + c.x) / 3, z = ((double)a.z + b.z + c.z) / 3;
        under += x > 28.46 && x < 35.57 && z > 0.002 && z < 3.555;
    }
    PURR_CHECK(under == 0);

    // What cuts nothing leaves nothing behind either
    ground(FLOOR, CRATES, 1, 0);
    act(19);
    const double line[3][2] = {{2, 2}, {8, 8}, {5, 5}}, two[2][2] = {{2, 2}, {8, 8}}, one[4][2] = {{3, 3}, {3, 3}, {3, 3}, {3, 3}};
    const double no_number[4][2] = {{2, 2}, {nan, 2}, {8, 8}, {2, 8}}, no_end[4][2] = {{2, 2}, {inf, 2}, {8, 8}, {2, 8}};
    const double thin[4][2] = {{2, 2}, {8, 2}, {8, 2.0001}, {2, 2.0001}};
    hole(3, line, -1);
    hole(2, two, -1);
    hole(4, one, -1);
    hole(0, one, -1);
    hole(4, no_number, -1);
    hole(4, no_end, -1);
    hole(4, thin, -1);
    w.Level.high = -11;
    hole(4, other_way, -1);
    w.Level.high = NAN;
    hole(4, other_way, -1);
    w.Level.high = 10;
    PURR_CHECK(cut_as(0, 0, "those that cut nothing"));
    act(19);
    const double twice[6][2] = {{12, 2}, {12, 2}, {14, 2}, {14, 4}, {12, 4}, {12, 2}};
    hole(6, twice, -1); // (a point more than once in a row is there once)
    PURR_CHECK(cut_as(4, -1, "points twice"));
}

// A hole goes before an area, and a later area before an earlier one
PURR_TEST(cut_areas)
{
    double all[34];
    ground(FLOOR, CRATES, 1, 0);
    crate(10, 10, 2, 2, 0, 0);
    act(2);
    PURR_CHECK(pieces_of() == 0); // (it was that already)
    crate(10, 10, 4, 4, 0, 3);
    crate(12, 10, 4, 4, 0, 5);
    crate(10, 10, 1, 1, 0, -1);
    PURR_CHECK(cut_as(4, -1, "areas"));
    areas_of(&w.Level.cut.mesh, all);
    PURR_CHECK(fabs(all[4] - 16) < 0.01 && fabs(all[6] - 60) < 0.01);
    crate(12, 10, 4, 4, 0, 3);
    PURR_CHECK(cut_as(4, -1, "over it again"));
    areas_of(&w.Level.cut.mesh, all);
    PURR_CHECK(fabs(all[4] - 76) < 0.01 && fabs(all[6]) < 0.01);

    // A path goes round one that's dear, but not a long way, and through none that it mayn't walk
    ground(CORRIDOR, CRATES, 1, 0);
    crate(10, 0.75, 1, 0.75, 0, 1);
    w.Level.by = 10;
    act(20);
    act(2);
    PURR_CHECK(sound("a dear place"));
    w.Level.from = (purr_float3){7, 0, 1};
    w.Level.to = (purr_float3){13, 0, 1};
    act(7);
    PURR_CHECK(w.Level.status == Navigation_PathStatus_Complete && count_of(w.Level.path) == 4 && fabsf(float3_at(w.Level.path, 1).z - 1.5f) < 0.001f);
    crate(10, 1.75, 1, 0.5, 0, 1);
    act(2);
    act(7);
    PURR_CHECK(w.Level.status == Navigation_PathStatus_Complete && count_of(w.Level.path) == 2);
    w.Level.mask = 1;
    act(7);
    PURR_CHECK(w.Level.status == Navigation_PathStatus_Partial);
}

// Only the ground between a hole's heights is cut, and on a slope it's cut where it's as high as they are
PURR_TEST(cut_between_heights)
{
    double all[34];
    ground(STAIRS, CRATES, 1, 0); // A ramp from 0 up to 6 over 20 m, 10 wide, and a floor at 6 over it
    w.Level.low = 1.5f;
    w.Level.high = 3;
    crate(10, 5, 20, 20, 0.2, -1);
    act(2);
    PURR_CHECK(sound("a band of the ramp"));
    areas_of(&w.Level.cut.mesh, all);
    PURR_CHECK(fabs(all[1] - 350) < 0.02);
    act(19);
    crate(10, 5, 1, 1, 0, -1); // The ramp is at 2.7 to 3.3 there
    act(2);
    PURR_CHECK(sound("a corner of a crate"));
    areas_of(&w.Level.cut.mesh, all);
    PURR_CHECK(fabs(all[1] - 398) < 0.02);
    w.Level.low = 5.99f;
    w.Level.high = 7;
    act(19);
    crate(5, 5, 1, 1, 0.5, -1);
    act(2);
    PURR_CHECK(sound("the floor over the ramp"));
    areas_of(&w.Level.cut.mesh, all);
    PURR_CHECK(fabs(all[1] - 396) < 0.02 && !is_cut(&w.Level.cut, 0) && !is_cut(&w.Level.cut, 1));
}

// A door over both walls shuts a corridor however it's turned, and one that's short of a wall by a centimetre doesn't
PURR_TEST(cut_door_shuts)
{
    const double halves[] = {0.002, 0.01, 0.15};
    ground(CORRIDOR, CRATES, 1, 0);
    w.Level.from = (purr_float3){1, 0, 1};
    w.Level.to = (purr_float3){19, 0, 1};
    for (int thick = 0; thick < 3; thick++) {
        for (int i = -60; i <= 60; i++) {
            const double turn = i * 0.02 + 0.0003 * i * i / 60;
            for (int way = 0; way < 2; way++) {
                act(19);
                crate(10 + i * 0.013, 1, halves[thick], 1 / cos(turn) + halves[thick] * fabs(tan(turn)) + (way ? 0.0002 : 0.3), turn, -1);
                act(2);
                act(7);
                if (w.Level.status != Navigation_PathStatus_Partial) printf("    turned by %g, %g thick\n", turn, halves[thick] * 2);
                PURR_REQUIRE(w.Level.status == Navigation_PathStatus_Partial);
                PURR_REQUIRE(float3_at(w.Level.path, count_of(w.Level.path) - 1).x < 13.5f);
                w.Level.from.z = 1;
                act(9);
                PURR_REQUIRE(w.Level.blocked);
            }
            // (Both of its corners there are short of it)
            act(19);
            const double half = 1 / cos(turn) - halves[thick] * fabs(tan(turn)) - 0.01 / cos(turn);
            crate(10 + sin(turn) * 0.5, 1 - cos(turn) * 0.5, halves[thick], half, turn, -1);
            act(2);
            act(7);
            PURR_REQUIRE(sound("a door ajar") && w.Level.status == Navigation_PathStatus_Complete);
        }
    }
}

// Paths round crates: there's one wherever there's a way, never through a crate, and as good as the shortest
PURR_TEST(cut_ways_round)
{
    double sum = 0, worst = 1;
    int found = 0;
    for (int seed = 1; seed <= 4; seed++) {
        ground(FLOOR, CRATES, seed, seed % 2 ? 50 : 15);
        act(2);
        read_outlines(w.Map.holes);
        dice_state = (uint64_t)seed;
        for (int i = 0; i < 50; i++) {
            w.Level.from = somewhere();
            w.Level.to = somewhere();
            act(7);
            const int count = count_of(w.Level.path);
            PURR_REQUIRE(w.Level.status != Navigation_PathStatus_Invalid);
            double ours = 0;
            for (int j = 1; j < count; j++) {
                const purr_float3 a = float3_at(w.Level.path, j - 1), b = float3_at(w.Level.path, j);
                ours += across(a, b);
                for (int x = 1; x < 40; x++) {
                    double near = 1e30;
                    PURR_REQUIRE(kind_at(0, a.x + ((double)b.x - a.x) * x / 40, 0, a.z + ((double)b.z - a.z) * x / 40, 0, &near) >= 0 || near < 0.002);
                }
            }
            if (w.Level.status != Navigation_PathStatus_Complete) continue;
            const double best = shortest(float3_at(w.Level.path, 0), float3_at(w.Level.path, count - 1), 0, 0, 40, 40);
            PURR_REQUIRE(best >= 0 && ours > best - 0.002);
            if (best < 1) continue;
            sum += ours / best;
            worst = fmax(worst, ours / best);
            found++;
        }
    }
    printf("    %d paths round crates: %.3f%% longer than the shortest, %.1f%% at most\n", found, (sum / found - 1) * 100, (worst - 1) * 100);
    PURR_CHECK(found > 190 && sum / found < 1.002 && worst < 1.08);
}

// A ray over a flat floor goes on until it comes to a hole or the floor's edge, and no further
static bool ray_right(int i)
{
    const purr_float4 b = w.Map.bounds;
    const double room = tolerance(&w.Map.ground) * 8;
    w.Level.from = somewhere();
    w.Level.to = somewhere();
    act(8);
    if (w.Level.triangle < 0) return true;
    w.Level.from = w.Level.hit;
    act(9);
    const purr_float3 from = w.Level.from, hit = w.Level.hit;
    double near = 1e30;
    for (int x = 1; x < 200; x++) {
        near = 1e30;
        const double px = from.x + ((double)hit.x - from.x) * x / 200, pz = from.z + ((double)hit.z - from.z) * x / 200;
        if (kind_at(0, px, 0, pz, 0, &near) >= 0 || near < room) continue;
        printf("    ray %d from (%g %g) to (%g %g) goes through a hole at (%g %g)\n", i, from.x, from.z, w.Level.to.x, w.Level.to.z, px, pz);
        return false;
    }
    if (!w.Level.blocked) return across(hit, w.Level.to) < room;
    near = fmin(fmin(fabs(hit.x - b.x), fabs(hit.x - b.z)), fmin(fabs(hit.z - b.y), fabs(hit.z - b.w)));
    kind_at(0, hit.x, 0, hit.z, 0, &near);
    if (near < room) return true;
    printf("    ray %d from (%g %g) to (%g %g) stops at (%g %g), %g off any hole\n", i, from.x, from.z, w.Level.to.x, w.Level.to.z, hit.x, hit.z, near);
    return false;
}

PURR_TEST(cut_rays)
{
    const int grounds[] = {CORRIDOR, FLOOR, FAR_OFF};
    for (int g = 0; g < 3; g++)
        for (int k = 0; k < KINDS; k++)
            for (int seed = 1; seed <= 3; seed++) {
                ground(grounds[g], k, seed, 12);
                act(2);
                read_outlines(w.Map.holes);
                dice_state = (uint64_t)seed;
                for (int i = 0; i < 100; i++) {
                    const bool right = ray_right(i);
                    if (!right) printf("    %s, %s, seed %d\n", ground_names[grounds[g]], kind_names[k], seed);
                    PURR_REQUIRE(right);
                }
            }
}

static double off_by(purr_float3 a, purr_float3 b) { return sqrt(pow((double)a.x - b.x, 2) + pow((double)a.y - b.y, 2) + pow((double)a.z - b.z, 2)); }

static double long_is(void)
{
    double all = 0;
    for (int i = 1; i < count_of(w.Level.path); i++) all += off_by(float3_at(w.Level.path, i - 1), float3_at(w.Level.path, i));
    return all;
}

// What's asked of a cut mesh is answered as by one made of its pieces alone, which knows nothing of being cut
PURR_TEST(cut_walked_as_any)
{
    for (int g = 0; g < GROUNDS; g++) {
        for (int k = 0; k < KINDS && g != GRID; k++) {
            ground(g, k, 2, 10);
            act(2);
            act(11);
            dice_state = 7;
            const double room = 0.002 + tolerance(&w.Map.ground);
            const float low = float3_at(w.Map.ground.vertices, 0).y;
            for (int i = 0; i < 40; i++) {
                w.Level.from = somewhere();
                w.Level.to = somewhere();
                w.Level.from.y = low + (float)(dice() * 4 - 1);
                w.Level.to.y = low + (float)(dice() * 4 - 1);
                w.Level.mask = dice() < 0.3 ? 1 + (int)(dice() * 7) : -1;
                act(8);
                const int triangle = w.Level.triangle;
                const purr_float3 near = w.Level.hit;
                act(13);
                PURR_REQUIRE((triangle < 0) == (w.Level.triangle < 0));
                PURR_REQUIRE(triangle < 0 || fabs(off_by(near, w.Level.from) - off_by(w.Level.hit, w.Level.from)) < room);
                // (Build joins what's nearly in one place, so nothing over a gap, and some of the slivers' rows)
                if (w.Level.cut.apart || g == SLIVERS) continue;
                act(9);
                const purr_float3 hit = w.Level.hit;
                const bool blocked = w.Level.blocked;
                act(14);
                PURR_REQUIRE(blocked == w.Level.blocked && off_by(hit, w.Level.hit) < room);
                act(7);
                const int status = (int)w.Level.status;
                const double ours = long_is();
                act(12);
                PURR_REQUIRE(status == (int)w.Level.status);
                // (Where areas cost more it's another way that's cheapest by the points it's looked for over)
                PURR_REQUIRE(g == BAKED_GRID || g == BAKED_TOLL || fabs(ours - long_is()) < room + ours * 0.1);
                w.Level.to = (purr_float3){w.Level.from.x + (float)dice() * 2 - 1, w.Level.from.y, w.Level.from.z + (float)dice() * 2 - 1};
                act(10);
                const purr_float3 slid = w.Level.hit;
                act(15);
                PURR_REQUIRE(off_by(slid, w.Level.hit) < room * 2);
            }
        }
    }
}

static int bucket(float at, float from, float cell, int count) { return (int)fminf(fmaxf(floorf((at - from) / cell), 0), (float)(count - 1)); }

// Each edge that has no ground of its own area across it is in all the buckets it may go through, and nothing else is in those:
// whichever way it came to be cut so
PURR_TEST(cut_has_edges_of_its_own)
{
    int all = 0, others = 0;
    for (int g = 0; g < GROUNDS; g++)
        for (int k = 0; k < KINDS; k++) {
            if (g == GRID && k != CRATES) continue; // (it's a large one)
            ground(g, k, 11, k == NASTY ? 8 : 24);
            w.Level.changes = 5;
            w.Level.by = 0.15f;
            for (int round = 0; round < 3; round++) {
                w.Level.seed = 9000 + round;
                if (round) act(round == 1 ? 18 : 4);
                act(2);
                const Navigation_CutGround *c = &w.Level.cut;
                const Navigation_NavMesh *m = &c->mesh;
                PURR_REQUIRE(count_of(m->rimStart) == m->gridCols * m->gridRows + 1 && int_at(m->rimStart, 0) == 0);
                PURR_REQUIRE(int_at(m->rimStart, m->gridCols * m->gridRows) == count_of(m->rimItems));
                int wanted = 0;
                for (int whole = 0; whole < c->triangles; whole++) {
                    parts_of(c, whole);
                    for (int i = 0; i < part_count; i++)
                        for (int e = 0; e < 3; e++) {
                            const int rim = parts[i] * 3 + e, next = int_at(m->neighbors, rim);
                            if (next >= 0 && area_at(m, next) == area_at(m, parts[i])) continue;
                            const purr_float3 a = corner(m, parts[i], e), b = corner(m, parts[i], e + 1);
                            for (int z = bucket(fminf(a.z, b.z), m->gridZ, m->gridCell, m->gridRows); z <= bucket(fmaxf(a.z, b.z), m->gridZ, m->gridCell, m->gridRows); z++)
                                for (int x = bucket(fminf(a.x, b.x), m->gridX, m->gridCell, m->gridCols); x <= bucket(fmaxf(a.x, b.x), m->gridX, m->gridCell, m->gridCols); x++) {
                                    int in = 0;
                                    for (int j = int_at(m->rimStart, z * m->gridCols + x); j < int_at(m->rimStart, z * m->gridCols + x + 1); j++) in += int_at(m->rimItems, j) == rim;
                                    PURR_REQUIRE(in == 1);
                                    wanted++;
                                }
                        }
                }
                PURR_REQUIRE(wanted == count_of(m->rimItems));
                all += wanted;
                others += wanted != count_of(w.Map.ground.rimItems);
            }
        }
    PURR_CHECK(all > 10000 && others > 20);
}

// One of many that moves changes what's near it, and next to nothing else in the mesh
PURR_TEST(cut_changes_what_is_near)
{
    const int grounds[] = {GRID, FLOOR};
    for (int i = 0; i < 2; i++) {
        ground(grounds[i], CRATES, 3, 50);
        act(2);
        int changed = 0;
        for (int which = 0; which < 5; which++) {
            // (`fresh` is what it was, so that the two are there to look at)
            act(3);
            w.Level.seed = 50 * 7 + which * 9;
            w.Level.changes = 1;
            act(6);
            act(2);
            const Navigation_NavMesh *a = &w.Level.fresh.mesh, *b = &w.Level.cut.mesh;
            const int n = count_of(a->neighbors) < count_of(b->neighbors) ? count_of(a->neighbors) : count_of(b->neighbors);
            for (int t = 0; t < n; t++) changed += int_at(a->neighbors, t) != int_at(b->neighbors, t);
        }
        PURR_CHECK(changed > 0 && changed < 2500); // of 71,424 on the grid, five times
    }
}

// Everywhere nearer to the outline than `by` is in the wider one, and nowhere much further off than that
static bool grown_right(int count, const double (*p)[2], double by, const char *what)
{
    static outline from, to;
    w.Level.by = (float)by;
    w.Level.corners = count;
    for (int i = 0; i < count; i++) w.Level.given.at[i] = (purr_float2){(float)p[i][0], (float)p[i][1]};
    act(17);
    from.count = count;
    memcpy(from.p, p, sizeof(double) * 2 * (size_t)count);
    to.count = count_of(w.Level.grown);
    if (to.count > 64) return false;
    for (int i = 0; i < to.count; i++) { const purr_float2 q = float2_at(w.Level.grown, i); to.p[i][0] = q.x; to.p[i][1] = q.y; }
    double low[2] = {1e30, 1e30}, high[2] = {-1e30, -1e30};
    for (int i = 0; i < count; i++) for (int k = 0; k < 2; k++) { low[k] = fmin(low[k], p[i][k] - by * 1.3); high[k] = fmax(high[k], p[i][k] + by * 1.3); }
    for (int i = 0; i < 4000; i++) {
        const double x = low[0] + (high[0] - low[0]) * dice(), z = low[1] + (high[1] - low[1]) * dice();
        double least = 1e30, near = 1e30;
        const bool in = goes_round(&from, x, z, &least) != 0 || least < by;
        const bool said = goes_round(&to, x, z, &near) != 0;
        if (near < 1e-5 * (1 + fabs(x) + fabs(z)) || in == said || (said && least < by * 1.09)) continue;
        printf("    %s: at (%g %g), %g off, it's %s\n", what, x, z, least, said ? "in" : "out");
        return false;
    }
    return true;
}

PURR_TEST(cut_grown)
{
    ground(FLOOR, CRATES, 1, 0);
    const double box[4][2] = {{10, 10}, {12, 10}, {12, 12}, {10, 12}}, other_way[4][2] = {{10, 12}, {12, 12}, {12, 10}, {10, 10}};
    PURR_CHECK(grown_right(4, box, 0.5, "a box") && count_of(w.Level.grown) == 8);
    PURR_CHECK(grown_right(4, other_way, 0.5, "a box the other way round") && count_of(w.Level.grown) == 8);
    const double point[1][2] = {{3, 4}}, line[2][2] = {{3, 4}, {8, 9}}, bent[4][2] = {{3, 4}, {8, 4}, {8, 9}, {8, 4}};
    PURR_CHECK(grown_right(1, point, 0.5, "a point"));
    PURR_CHECK(grown_right(2, line, 0.5, "a line"));
    PURR_CHECK(grown_right(4, bent, 0.5, "a line with a bend"));
    const double hollow[8][2] = {{2, 2}, {8, 2}, {8, 8}, {2, 8}, {2, 6}, {6, 6}, {6, 4}, {2, 4}};
    for (double by = 0.1; by < 4; by *= 1.5) PURR_CHECK(grown_right(8, hollow, by, "a hollow one"));
    const double ring[10][2] = {{2, 30}, {8, 30}, {8, 36}, {2, 36}, {2, 30}, {4, 32}, {4, 34}, {6, 34}, {6, 32}, {4, 32}};
    PURR_CHECK(grown_right(10, ring, 0.5, "a ring"));

    // Any with no side through another: a star's corners in order round its middle
    for (int seed = 0; seed < 200; seed++) {
        dice_state = (uint64_t)seed;
        double star[12][2];
        const int count = 3 + (int)(dice() * 10);
        for (int i = 0; i < count; i++) {
            const double far = 0.05 + dice() * 3, turn = (seed % 2 ? 1 : -1) * i * 6.283185307 / count;
            star[i][0] = (float)(20 + cos(turn) * far);
            star[i][1] = (float)(20 + sin(turn) * far);
        }
        PURR_REQUIRE(grown_right(count, star, 0.05 + dice() * 2, "a star"));
    }

    // One that crosses itself: all there is between its corners, so what's in it or near it is in the wider one
    const double itself[4][2] = {{20, 2}, {22, 4}, {22, 2}, {20, 4}}, around[4][2] = {{20, 2}, {22, 2}, {22, 4}, {20, 4}};
    PURR_CHECK(grown_right(4, around, 0.5, "around it"));
    const purr_float2 first = float2_at(w.Level.grown, 0);
    PURR_CHECK(first.x == 0 || count_of(w.Level.grown) == 8);
    for (int i = 0; i < 4; i++) w.Level.given.at[i] = (purr_float2){(float)itself[i][0], (float)itself[i][1]};
    w.Level.corners = 4;
    act(17);
    PURR_CHECK(count_of(w.Level.grown) == 8);

    // By nothing it stays as it is
    w.Level.by = 0;
    act(17);
    PURR_CHECK(count_of(w.Level.grown) == 4 && float2_at(w.Level.grown, 1).x == 22);
}

// Two crates that one who's half a metre wide just goes between, and just doesn't
PURR_TEST(cut_as_wide_as_who_walks)
{
    for (int i = 0; i < 2; i++) {
        ground(CORRIDOR, CRATES, 1, 0);
        w.Level.from = (purr_float3){1, 0, 1};
        w.Level.to = (purr_float3){19, 0, 1};
        const double gap = i ? 0.45 : 0.55;
        const double down[4][2] = {{10, -1}, {11, -1}, {11, 1 - gap / 2}, {10, 1 - gap / 2}}, up[4][2] = {{10, 1 + gap / 2}, {11, 1 + gap / 2}, {11, 3}, {10, 3}};
        w.Level.by = 0.25f;
        hole(4, down, -1);
        hole(4, up, -1);
        act(18);
        act(2);
        act(7);
        PURR_CHECK(w.Level.status == (i ? Navigation_PathStatus_Partial : Navigation_PathStatus_Complete));
        PURR_CHECK(sound("two of them wider"));
    }
}
