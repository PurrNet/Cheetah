#pragma once

// The NavMeshes baked in an engine's editor, as its front end hands them over (bake.h, "navmeshes"), as the rows of
// packages/navigation (Navigation.Baked). purr unity reads its exports with this too: it bakes the prefabs and scenes
// itself, so it knows which object has which NavMesh.
//
//   "navmeshes": {
//     "meshes": [{ "name": "N_arena", "called": "arena.tscn", "at": 1, "agent": "Humanoid", "first": true,
//       "step": 0.4, "reach": 0.25, "vertices": [0, 0, 0, 0, 0, 4, 4, 0, 0], "indices": [0, 1, 2], "areas": [0],
//       "costs": [1, 4], "entering": [0, 2], "layers": [1, 6],
//       "links": [{ "start": [1, 0, 1], "end": [1, -3, 6], "bothWays": false, "area": 2, "reach": 0.5 }] }],
//     "asks": [{ "agent": "Large", "said": "Navigation.For(\"Large\").FindPath", "at": 2 },
//       { "agent": "", "said": "The PurrNavigationAgent3D of player.tscn", "walks": true, "at": 1 }]
//   }
//
// `vertices` are three numbers each, +y up, in the place the surface's entity gives them; `indices` three a triangle,
// facing either way; `areas` one a triangle (0 to 31), or none: all 0. `costs`, `entering` and `layers` are the areas',
// as the package has them. `asks` is where the game's code asks a baked NavMesh, by the agent type it names ("" for none), and
// each of its agents that walks one.
//
// `links` are those the bake made, not those placed on objects, which are entities (Navigation.Link): each as
// Navigation.BakedLink has it, of which only `start` and `end` must be said, in metres and in the space of `vertices`. What one
// costs is as the engine says it, as `costs` are.
//
// An engine bakes a big NavMesh in tiles, and one in regions of its own: the triangles on either side of a border have
// corners in other places along it, and at other heights. The package walks from a triangle to one with the same two
// corners, so the reader joins the rest: borders that run along each other seen from above, `reach` apart at the most
// (0: only what the numbers' rounding leaves) and `step` in height, are cut at each other's corners, and each piece has
// its neighbor. An engine of regions says which triangles are each one's, in order: `"regions": [{ "triangles": 2 },
// { "triangles": 1, "apart": true }]`. Then `reach` is from one region to another, never over a thin wall within one, and not
// to one that's `apart`. Which is who they are: `neighbors` is written, and so is all else the package's Build works out.

#include "bake.h"

typedef struct bake_navmesh {
    const graph_json *is;
    str name, called, agent;
    bool first;
    int points, triangles;
    float *xyz;     // Three a point
    int *corners;   // Three a triangle
    int *areas;     // One a triangle
    int *neighbors; // Three a triangle, -1 for none
    int joined;     // How many of those are across a border the reader joined
    float climb;    // The most that two of those are apart in height
} bake_navmesh;

// NULL after saying what's wrong with it
bake_navmesh *bake_navmesh_read(baker *b, const graph_json *is);
void bake_navmesh_write(baker *b, const bake_navmesh *mesh);

// What the game's code asks of baked NavMeshes, held to those there are: `agents` are their agent types, "" among them
// where one is the project's first. The first of what's wrong with an ask, or false. `problem` and `fix` in the host's words,
// of an agent of the match that `walks` one, or of a call that asks one
bool bake_navmesh_lacks(diag_host host, const str *agents, int count, str asked, bool walks, sb *problem, sb *fix);
