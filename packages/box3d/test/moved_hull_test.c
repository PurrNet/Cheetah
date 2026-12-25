// A hull moved without cooking it again (moved_hull.purr): a HullCollider's move (moveScale, moveRotation, moveOffset)
// puts the hull cooked where it rests where the move says, each tick, as a Convex MeshCollider on an animated bone is
// moved. A ray finds it there; the match is the same, tick by tick, where C's world is
// made again from the match's image before every tick and nothing cooked before is kept (so every hull is cooked
// again, from its rest and the move alone); and what a moved hull costs a tick, beside a box moved the same.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "box3d/collision.h"
#include "box3d/math_functions.h"
#include "moved_hull.h"
#include "purr/math.h"
#include "purr/net.h"
#include "purr/time.h"
#include "purr_test.h"

// bridge.c
void b3t_forget(void);

#define DT (1.0f / 60.0f)

// The match's hashes over its ticks, on every platform and in every configuration
#define MOVED_HULL_HASH UINT64_C(0x5dac381d02d8daa2)

enum { TICKS = 120 };

static uint64_t hashes[TICKS];

static uint64_t play(purr_world *w, const bool again)
{
    b3t_forget();
    purr_world_init(w, DT);
    uint64_t sequence = 0;
    for (int i = 0; i < TICKS; i++) {
        if (again) b3t_forget(); // C's world made from the match's image, and every hull cooked again
        purr_world_tick(w);
        const uint64_t hash = purr_world_hash(w);
        if (!again) hashes[i] = hash;
        else PURR_CHECK(hashes[i] == hash);
        sequence = purr_hash_more(sequence, &hash, sizeof hash);
    }
    return sequence;
}

PURR_TEST(box3d_moved_hull_follows_its_move)
{
    static purr_world w;
    b3t_forget();
    purr_world_init(&w, DT);
    float lowest = 1e9f, highest = -1e9f;
    int checked = 0;
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        if (i == 0) continue; // The ball is made at the end of the first
        const Seen seen = w.Seen;
        // The ball's top, 0.98 of its radius up (its first point), scaled, above where the move put it
        const float top = seen.at.y + 0.245f * seen.scale;
        if (!seen.hit || purr_abs_f(seen.top - top) >= 0.01f)
            printf("  tick %d: at (%g %g %g) by %g, met %d at %g, not %g\n", i, (double)seen.at.x, (double)seen.at.y,
                   (double)seen.at.z, (double)seen.scale, (int)seen.hit, (double)seen.top, (double)top);
        PURR_CHECK(seen.hit && purr_abs_f(seen.top - top) < 0.01f);
        PURR_CHECK(!seen.beside);
        if (seen.at.x < lowest) lowest = seen.at.x;
        if (seen.at.x > highest) highest = seen.at.x;
        checked++;
    }
    PURR_CHECK(checked == TICKS - 1 && lowest < -0.9f && highest > 0.9f); // It went a metre each way
    purr_world_free(&w);
}

PURR_TEST(box3d_moved_hull_is_its_rest_and_move_alone)
{
    static purr_world a, b;
    const uint64_t first = play(&a, false);
    const uint64_t again = play(&b, true);
    printf("  moved hull sequence: %016llx\n", (unsigned long long)first);
    PURR_CHECK(first == again);
    PURR_CHECK(first == MOVED_HULL_HASH);
    purr_world_free(&a);
    purr_world_free(&b);
}

// The least a tick of 16 hulls or 16 boxes took, moved or still
static double least(const int hulls, const int boxes, const bool still, const bool cooked)
{
    static purr_world w;
    b3t_forget();
    purr_world_init(&w, DT);
    w.Bench.hulls = hulls;
    w.Bench.boxes = boxes;
    w.Bench.cooked = cooked;
    double best = 1e30;
    for (int i = 0; i < 16; i++) {
        w.Bench.still = still;
        const double start = (double)purr_time_now_ns() * 1e-9;
        purr_world_tick(&w);
        const double took = (double)purr_time_now_ns() * 1e-9 - start;
        if (i >= 4 && took < best) best = took; // Past the ticks that make them
    }
    purr_world_free(&w);
    return best;
}

static double median_cost(double samples[5])
{
    for (int i = 1; i < 5; i++) {
        const double value = samples[i];
        int j = i;
        while (j > 0 && samples[j - 1] > value) {
            samples[j] = samples[j - 1];
            j--;
        }
        samples[j] = value;
    }
    return samples[2];
}

// What moving a hull costs a tick, against a box moved the same and the hull cooked again instead: each a kinematic
// body's, its shape moved, turned and scaled every tick (a box's offset, rotation and size; a hull's move, or its
// offset, rotation and scale), less the same bodies left still
PURR_TEST(box3d_moved_hull_cost)
{
    enum { COUNT = 16 };
    // Pair each measurement with a nearby baseline. One slow stretch of still ticks
    // must not outweigh the small cost of moving boxes on a shared runner.
    // Under a machine's full load a box's few tenths of a microsecond can still come out below nothing: measured
    // again then, to a limit.
    double hull = 0, box = 0, cooked = 0;
    for (int go = 0; go < 8 && !(hull > 0 && box > 0 && cooked > hull); go++) {
        double hulls[5], boxes[5], recooked[5];
        for (int i = 0; i < 5; i++) {
            const double hulls_still = least(COUNT, 0, true, false);
            hulls[i] = (least(COUNT, 0, false, false) - hulls_still) / COUNT;
            recooked[i] = (least(COUNT, 0, false, true) - hulls_still) / COUNT;
            const double boxes_still = least(0, COUNT, true, false);
            boxes[i] = (least(0, COUNT, false, false) - boxes_still) / COUNT;
        }
        hull = median_cost(hulls);
        box = median_cost(boxes);
        cooked = median_cost(recooked);
    }
    printf("[measured] a hull of 50 points moved a tick: %.2f us; a box moved the same: %.2f us; the hull cooked again "
           "instead: %.2f us (%d of each on kinematic bodies, less the same still; median of 5 pairs of 12-tick minima)\n",
           hull * 1e6, box * 1e6, cooked * 1e6, COUNT);
    PURR_CHECK(hull > 0 && box > 0 && cooked > hull);
}

static bool close_f(const float a, const float b, const float tol)
{
    const float scale = purr_max_f(1.0f, purr_max_f(purr_abs_f(a), purr_abs_f(b)));
    return purr_abs_f(a - b) <= tol * scale;
}

static bool close_v3(const b3Vec3 a, const b3Vec3 b, const float tol)
{
    return close_f(a.x, b.x, tol) && close_f(a.y, b.y, tol) && close_f(a.z, b.z, tol);
}

static bool close_m3(const b3Matrix3 a, const b3Matrix3 b, const float tol)
{
    return close_v3(a.cx, b.cx, tol) && close_v3(a.cy, b.cy, tol) && close_v3(a.cz, b.cz, tol);
}

// Rigid, uniform-scaled, non-uniform-scaled and reflected moves of a hull keep unit normals, valid face planes,
// edge cosines, centroid, volume, surface area, inner radius and inertia matching a fresh recompute within tolerance.
PURR_TEST(box3d_moved_hull_matches_recompute)
{
    b3t_forget();
    // Asymmetric hull of 32 points offset from the origin so centroid, planes and inertia are all non-trivial
    b3Vec3 raw[32];
    for (int i = 0; i < 32; i++) {
        const float y = 1.0f - 2.0f * ((float)i + 0.5f) / 32.0f;
        const float r = purr_sqrt_f(1.0f - y * y);
        const float angle = 2.4f * (float)i;
        raw[i] = (b3Vec3){
            0.3f + 0.45f * r * purr_cos_f(angle),
            -0.2f + 0.30f * y,
            0.15f + 0.60f * r * purr_sin_f(angle),
        };
    }
    b3HullData *rest = b3CreateHull(raw, 32, 32);
    PURR_REQUIRE(rest != NULL);

    uint8_t *buf = malloc((size_t)rest->byteCount + 64u);
    PURR_REQUIRE(buf != NULL);
    b3HullData *moved = (b3HullData *)(void *)(buf + ((64u - (uintptr_t)buf % 64u) % 64u));

    const b3Vec3 axis1 = b3Normalize((b3Vec3){0.3f, 0.7f, -0.5f});
    const b3Vec3 axis2 = b3Normalize((b3Vec3){-0.8f, 0.2f, 0.4f});
    const struct {
        b3Transform xf;
        b3Vec3 scale;
    } cases[] = {
        // Rigid move (scale = 1, 1, 1)
        {{{1.75f, -2.5f, 3.25f}, b3MakeQuatFromAxisAngle(axis1, 1.1f)}, {1.0f, 1.0f, 1.0f}},
        // Rigid move with identity rotation
        {{{-4.0f, 0.5f, 2.0f}, b3Quat_identity}, {1.0f, 1.0f, 1.0f}},
        // Uniform positive scales
        {{{0.5f, 1.25f, -1.75f}, b3MakeQuatFromAxisAngle(axis2, 2.3f)}, {1.75f, 1.75f, 1.75f}},
        {{{-1.0f, 3.0f, 0.25f}, b3MakeQuatFromAxisAngle(axis1, -0.8f)}, {0.4f, 0.4f, 0.4f}},
        // Non-uniform scale (recompute path)
        {{{2.0f, -1.0f, 0.5f}, b3MakeQuatFromAxisAngle(axis2, 0.6f)}, {1.5f, 0.7f, 2.0f}},
        // Reflected scales (recompute path)
        {{{0.25f, -0.5f, 1.0f}, b3MakeQuatFromAxisAngle(axis1, 0.9f)}, {-1.0f, 1.0f, 1.0f}},
        {{{-0.5f, 1.5f, -0.25f}, b3MakeQuatFromAxisAngle(axis2, -1.4f)}, {-1.2f, -1.2f, -1.2f}},
    };

    const int restCount = rest->vertexCount;
    const b3Vec3 *restPoints = b3GetHullPoints(rest);
    b3Vec3 transformed[256];

    for (size_t c = 0; c < sizeof cases / sizeof cases[0]; c++) {
        PURR_REQUIRE(b3TransformHullInto(rest, cases[c].xf, cases[c].scale, moved));
        PURR_CHECK(moved->hash != 0);

        // Fresh hull cooked from the exact transformed vertices
        const b3Matrix3 R = b3MakeMatrixFromQuat(cases[c].xf.q);
        for (int i = 0; i < restCount; i++) {
            transformed[i] = b3Add(b3MulMV(R, b3Mul(cases[c].scale, restPoints[i])), cases[c].xf.p);
        }
        b3HullData *fresh = b3CreateHull(transformed, restCount, restCount);
        PURR_REQUIRE(fresh != NULL);

        // Bulk properties and bounds match fresh recompute
        PURR_CHECK(close_v3(moved->center, fresh->center, 1e-4f));
        PURR_CHECK(close_f(moved->volume, fresh->volume, 1e-4f));
        PURR_CHECK(close_f(moved->surfaceArea, fresh->surfaceArea, 1e-4f));
        PURR_CHECK(close_f(moved->innerRadius, fresh->innerRadius, 1e-4f));
        PURR_CHECK(close_v3(moved->aabb.lowerBound, fresh->aabb.lowerBound, 1e-5f));
        PURR_CHECK(close_v3(moved->aabb.upperBound, fresh->aabb.upperBound, 1e-5f));
        PURR_CHECK(close_m3(moved->centralInertia, fresh->centralInertia, 1e-4f));

        // Every face plane: unit normal, center strictly inside, matches Newell on moved's own vertices
        const b3Vec3 *pts = b3GetHullPoints(moved);
        const b3HullFace *faces = b3GetHullFaces(moved);
        const b3HullHalfEdge *edges = b3GetHullEdges(moved);
        const b3Plane *planes = b3GetHullPlanes(moved);
        const float *cosines = b3GetHullEdgeCosines(moved);

        for (int f = 0; f < moved->faceCount; f++) {
            const b3Plane pl = planes[f];
            const float nlen = b3Length(pl.normal);
            PURR_CHECK(purr_abs_f(nlen - 1.0f) < 1e-5f);
            PURR_CHECK(b3Dot(pl.normal, moved->center) - pl.offset < 0.0f);

            int count = 0;
            b3Vec3 centroid = b3Vec3_zero;
            b3Vec3 normal = b3Vec3_zero;
            const uint8_t start = faces[f].edge;
            uint8_t cur = start;
            const b3Vec3 origin = pts[edges[cur].origin];
            do {
                const b3HullHalfEdge *e = edges + cur;
                const b3HullHalfEdge *tw = edges + e->twin;
                const b3Vec3 v1 = b3Sub(pts[e->origin], origin);
                const b3Vec3 v2 = b3Sub(pts[tw->origin], origin);
                count++;
                centroid = b3Add(centroid, v1);
                normal.x += (v1.y - v2.y) * (v1.z + v2.z);
                normal.y += (v1.z - v2.z) * (v1.x + v2.x);
                normal.z += (v1.x - v2.x) * (v1.y + v2.y);
                cur = e->next;
            } while (cur != start);
            centroid = b3Add(b3MulSV(1.0f / (float)count, centroid), origin);
            normal = b3MulSV(1.0f / b3Length(normal), normal);
            const float offset = b3Dot(normal, centroid);
            PURR_CHECK(close_v3(pl.normal, normal, 1e-4f));
            PURR_CHECK(close_f(pl.offset, offset, 1e-4f));
        }

        // Edge cosines match dot(n_face0, n_face1)
        for (int e = 0; e < moved->edgeCount / 2; e++) {
            const float expected = b3Dot(planes[edges[2 * e].face].normal, planes[edges[2 * e + 1].face].normal);
            PURR_CHECK(close_f(cosines[e], expected, 1e-5f));
        }

        b3DestroyHull(fresh);
    }

    free(buf);
    b3DestroyHull(rest);
    b3t_forget();
}
