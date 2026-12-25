#pragma once

#include <stdint.h>

#include "purr/color.h"
#include "purr/list.h"
#include "purr/math.h"

// Meshes as code holds them: vertices and triangles in memory, which the
// program a game runs inside shows however it likes. Nothing here draws.

// A mesh's corner: where it is, where in an image it reads ((0, 0) is the
// first pixel's outer corner, (1, 1) the last one's), and its color. Purr's
// `Vertex` is the same.
typedef struct purr_vertex {
    purr_float2 position;
    purr_float2 uv;
    purr_color color;
} purr_vertex;

// A 3D mesh's corner, as a mesh's but in 3D. Purr's `Vertex3` is the same.
typedef struct purr_vertex3 {
    purr_float3 position;
    purr_float2 uv;
    purr_color color;
} purr_vertex3;

// A Mesh<V> as Purr has one: its vertices, a list of the game's vertex struct,
// and its indices, a list of ints, three a triangle. Both are the pack's (a
// mesh is an asset's: purr/pack.h) or the mesh's own, so nothing writes them.
typedef struct purr_mesh_lists {
    purr_list vertices;
    purr_list indices;
} purr_mesh_lists;

// A mesh's levels of detail: simpler lists
// of triangles over its own vertices, each about half the one before, for
// whatever shows the mesh to pick from by how big it is on screen. `error` is
// how far a level's surface is from the full mesh's, in the mesh's units,
// never less than the level before's. `center` and `radius` are a ball all of
// the mesh is in. A mesh marked [LOD] in Purr has them made as the game is
// built (purr/pack.h, purr_pack_list_levels).
enum { PURR_MESH_LEVELS = 7 }; // After the full mesh, at the most

typedef struct purr_mesh_levels {
    float multiplier; // Asset error tolerance multiplier; zero defaults to 1
    float center[3];
    float radius;
    uint32_t count;
    float error[PURR_MESH_LEVELS];
    uint32_t first[PURR_MESH_LEVELS];   // Each level's triangles in `index`...
    uint32_t indices[PURR_MESH_LEVELS]; // ...three indices each
    const uint32_t *index;
    uint32_t index_count;
} purr_mesh_levels;

// A static Mesh<V> the game made, Mesh(vertices, indices): what its two lists
// hold, as a number with its top bit set, which no asset's id has (they're
// positive), and the same on every machine. It's worked out once, as the
// mesh is made; the lists are its own after, which nothing writes.
uint64_t purr_mesh_key(purr_list vertices, uint32_t vertex_size, purr_list indices);
