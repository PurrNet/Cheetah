#include "hulls.h"

#include <math.h>
#include <stdlib.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wlanguage-extension-token" // Its B3_FORCE_INLINE, as Box3D is built (-w)
#include "../../packages/box3d/box3d/src/box3d/collision.h"
#include "../../packages/box3d/box3d/src/box3d/constants.h"
#pragma clang diagnostic pop
#include "../../packages/box3d/box3d_limits.h"

// Each point scaled, then turned, then moved by the floats written, none further than 1,000 km; and Box3D's own hull of them,
// which keeps the points furthest out that fit its 128 corners, faces and edges and says whether that left one out
// (b3CreateHullCut)
baked_hull box3d_hull_of(const float *xyz, const int count, const float placed[10], int *corners)
{
    const float *v = placed;
    *corners = 0;
    if (count < 4 || count > BOX3D_HULL_POINTS || v[0] == 0 || v[1] == 0 || v[2] == 0) return BAKED_HULL_FLAT;
    const bool turned = !(v[6] == 0 && v[7] == 0 && v[8] == 0 && v[9] == 1);
    const b3Quat as_written = {{v[6], v[7], v[8]}, v[9]};
    const b3Quat turn = b3IsValidQuat(as_written) ? as_written : b3NormalizeQuat(as_written);
    b3Vec3 *points = malloc((size_t)count * sizeof *points);
    if (!points) abort();
    baked_hull state = BAKED_HULL_KEPT;
    for (int i = 0; i < count && state == BAKED_HULL_KEPT; i++) {
        b3Vec3 p = {xyz[3 * i] * v[0], xyz[3 * i + 1] * v[1], xyz[3 * i + 2] * v[2]};
        if (turned) p = b3RotateVector(turn, p);
        points[i] = (b3Vec3){p.x + v[3], p.y + v[4], p.z + v[5]};
        if (!(fabsf(points[i].x) <= 1e6f && fabsf(points[i].y) <= 1e6f && fabsf(points[i].z) <= 1e6f)) state = BAKED_HULL_FAR;
    }
    bool cut = false;
    b3HullData *hull = state == BAKED_HULL_KEPT ? b3CreateHullCut(points, count, B3_MAX_HULL_VERTICES, &cut) : NULL;
    if (hull) {
        state = cut ? BAKED_HULL_CUT : BAKED_HULL_KEPT;
        *corners = hull->vertexCount;
        b3DestroyHull(hull);
    } else if (state == BAKED_HULL_KEPT) {
        state = BAKED_HULL_FLAT;
    }
    free(points);
    return state;
}
