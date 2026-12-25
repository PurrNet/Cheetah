#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The levels of detail of a mesh: simpler
// triangle lists over the mesh's own vertices, each about half the one
// before. purrc makes them for an asset marked [LOD] as the game is built.
// No vertex is added, moved or copied: a level only names fewer.
//
// Triangles go by collapsing an edge onto one of its ends, the cheapest
// first, by how far the surface and what's on it (normals, uvs, colors) move.
// Open edges only collapse along themselves, and so do the seams where a
// position has two uvs, colors or tangent handedness, so no hole opens and no
// texture tears.
//
// Everything is basic float arithmetic on doubles in a fixed order, so a mesh
// gives the same levels whichever machine makes them. Its numbers may be
// anything: an index past the vertices, a triangle with two corners in one
// place and a position that's no number are left out, and a mesh past
// PURR_MESH_LOD_VERTICES_MOST or PURR_MESH_LOD_TRIANGLES_MOST, or one whose
// memory can't be had, gets no levels.

enum { PURR_MESH_LOD_MOST = 7 }; // Levels after the full mesh, at the most

// The fewest triangles a game's mesh has levels with: levels only pay by the triangles they take off, against
// what picking one costs each instance, so a mesh of fewer has none at all, and draws as one with no [LOD] does.
enum { PURR_MESH_LOD_MESH_LEAST = 1000 };
// ...and the fewest a level of one is made with: a level costs a draw call more where it's in use, and one of
// fewer takes too little off to pay for it.
enum { PURR_MESH_LOD_TRIANGLES_LEAST = 64 };
// The most a mesh can have and get levels: past them, its numbers would outgrow what the maker counts in
enum { PURR_MESH_LOD_VERTICES_MOST = 1 << 26, PURR_MESH_LOD_TRIANGLES_MOST = 1 << 26 };

// What's weighed of a mesh. `position` is 3 floats a vertex; the others are
// NULL where there's nothing to weigh.
typedef struct purr_mesh_lod_source {
    uint32_t vertices;
    const float *position;
    const float *normal;  // 3
    const float *uv;      // 2
    const float *uv2;     // 2
    const float *color;   // 4
    const float *tangent; // 4: only handedness is a hard seam; not part of the error metric
    const uint32_t *index;
    uint32_t indices; // Three a triangle
    // How much more than their distance apart moving vertex `from` onto `to` costs, as a share of that
    // distance, or NULL: a skinned mesh's is how differently the two follow their bones
    float (*apart)(void *user, uint32_t from, uint32_t to);
    void *user;
    uint32_t mesh_least;      // A mesh of fewer triangles has no levels: PURR_MESH_LOD_MESH_LEAST for a game's meshes
    uint32_t triangles_least; // No level has fewer triangles than this: PURR_MESH_LOD_TRIANGLES_LEAST for a game's meshes
} purr_mesh_lod_source;

typedef struct purr_mesh_lod {
    float center[3]; // A ball all of the mesh is in, in the mesh's own units
    float radius;
    uint32_t levels;
    uint32_t first[PURR_MESH_LOD_MOST]; // Each level's triangles in `index`...
    uint32_t count[PURR_MESH_LOD_MOST]; // ...three indices each
    float error[PURR_MESH_LOD_MOST];    // How far its surface is from the full mesh's, in the mesh's units: never less than the level before's
    uint32_t *index;
    uint32_t indices;
} purr_mesh_lod;

// The levels of `source`, which may be none: a mesh that's simple already, one whose seams and edges leave
// nothing to take, one too big, or one whose memory couldn't be had. The ball is always given.
void purr_mesh_lod_make(const purr_mesh_lod_source *source, purr_mesh_lod *out);

void purr_mesh_lod_free(purr_mesh_lod *lod);

// How a skinned mesh's vertices follow their bones, for its levels (purr_mesh_lod_source.apart, with
// purr_mesh_lod_bones_apart and this as its user): each vertex's influences, a palette and a weight each.
typedef struct purr_mesh_lod_bones {
    uint32_t vertices;
    uint32_t *first, *count;
    uint32_t *palette;
    float *weight;
} purr_mesh_lod_bones;

// The bones' weights of a skinned model's `vertices` vertices, from its canonical bytes (purr/skinned_data.h):
// false, with none, for bytes that aren't a model of that many, or no room, and the levels are then made as a
// mesh that follows no bones.
bool purr_mesh_lod_bones_of(const uint8_t *model, size_t size, uint32_t vertices, purr_mesh_lod_bones *out);
void purr_mesh_lod_bones_free(purr_mesh_lod_bones *bones);
// How differently two vertices follow their bones: 0 for the same weights on the same bones, 1 for bones that
// share nothing.
float purr_mesh_lod_bones_apart(void *user, uint32_t from, uint32_t to);
