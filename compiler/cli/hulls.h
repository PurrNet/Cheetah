#pragma once

#include "../src/baked_shapes.h"

// The match's hull of a mesh's points, built as the package builds it (packages/box3d/shapes.inc, live_hull) with Box3D's own
// code (purr_cli_hull, CMakeLists.txt), so that what's said at build of a hull with no inside, or of one that keeps fewer
// corners than its mesh has, is so in the match.
baked_hull box3d_hull_of(const float *xyz, int count, const float placed[10], int *corners);
