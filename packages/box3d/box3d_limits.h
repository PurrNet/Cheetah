#pragma once

// What Box3D's shapes can have in a match, at the most, on every machine. The one place each is said: the package holds a
// match to them (bridge.c, shapes.inc), purrc makes the room for a game's own (compiler/src/collision_room_codegen.inc), and
// purr says at build which of a scene's are over (compiler/src/baked_shapes.c, compiler/cli/unity_meshes.inc). A front end's
// bake writes what its scene has and repeats none of them.
enum {
    BOX3D_MESH_POINTS = 1 << 20,   // Points, and triangles, of one mesh
    BOX3D_HULL_POINTS = 65536,     // Points a hull is made of; the hull itself has at most 128 corners, faces and edges
    BOX3D_HEIGHTS = 2049 * 2049,   // Heights of one height field: Unity's largest terrain
    BOX3D_GEOMETRY_LEAST = 160,    // MiB for the collision meshes and height fields of a match of any game, cooked
    BOX3D_GEOMETRY_MOST = 1024,    // ...and of one whose own come to more
};
