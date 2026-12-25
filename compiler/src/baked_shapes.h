#pragma once

#include "ast.h"

// The colliders a program is written with that a physics package can make nothing of, said at their objects before anything
// runs: what a scene's bake wrote of a flat ConvexPolygonShape3D, a box with a size of 0 or a mesh of too many points, in
// whichever engine, falls through the world. The package says the same in the match, of one its code made (purr/refused.h).
typedef enum baked_hull {
    BAKED_HULL_KEPT,
    BAKED_HULL_CUT,  // Over the limit of corners, faces or edges: a smaller one
    BAKED_HULL_FLAT, // No inside
    BAKED_HULL_FAR,  // A point over 1,000 km from its body, or no number
} baked_hull;

// What the match's hull of `count` points is, each scaled by placed[0..2], turned by the quaternion placed[6..9] and moved by
// placed[3..5]: Box3D's own, which the purr command has (compiler/cli/hulls.c). Its corners into `corners`.
typedef baked_hull (*baked_hull_of)(const float *xyz, int count, const float placed[10], int *corners);

// `hull` NULL (purrc): hulls aren't built, and the rest is said.
void baked_shapes_check(const program *prog, baked_hull_of hull);
