<!-- Written by the framework's docs tool from its shared page geometry.md: edit that page and write it again, not this file. -->

# Procedural geometry

`Geometry.Mesh` builds a mesh in simulated code: boxes, spheres, cylinders and height grids added together, close
points welded, normals and tangents worked out. It is the match's own math, so a mesh made from the match's values
has the same bits on every machine. Hand it to a mesh collider to make it the ground, or to
`Navigation.NavMesh` to walk AI over it (see [Navigation](navigation.md)).

```ts
import { defineEntity, Events, Geometry, on, Physics3D, PurrMeshCollider, Simulated, Vec2, Vec3, type f32, type i32 } from "@purrnet/cheetah";

export class Island extends Simulated {
    triangles: i32 = 0;
    middle = Vec3.zero;

    @on(Events.EarlySpawned)
    build() {
        const heights: f32[] = [];
        for (let z = 0; z <= 8; z++)
            for (let x = 0; x <= 8; x++)
                heights.push(0.25 * (x + z));

        const mesh = new Geometry.Mesh();
        mesh.addGrid(Vec3.zero, new Vec2(16, 16), 8, 8, heights);
        mesh.addCylinder(new Vec3(0, 2, 0), 1.5, 2, 8);
        mesh.weld(0.001);
        mesh.recalculateNormals();

        this.triangles = mesh.triangleCount();
        this.middle = mesh.getBounds().center();
        PurrMeshCollider.set(this, mesh);
    }
}

// Land.spawn() makes it: the mesh collides as the static body beside it
export const Land = defineEntity({
    island: Island,
    body: new Physics3D.Body({ type: "static" }),
});
```

A grid of 8 by 8 cells has 9 by 9 corners: its heights are one a corner, a row along x, then the next along z (or
none, for flat ground).

## What a mesh has

| Member | What it does |
|---|---|
| `addBox(center, size)`, `addSphere(center, radius, segments, rings)`, `addCylinder(center, radius, height, segments)`, `addGrid(center, size, cellsX, cellsZ, heights?)` | Add a shape |
| `append(other)` | Adds another mesh's triangles |
| `transform(offset, rotation, scale)` | Moves, turns and scales every vertex |
| `weld(tolerance)` | Makes vertices closer than `tolerance` one |
| `flipWinding()` | Turns every triangle and normal over |
| `recalculateNormals()`, `recalculateTangents()` | Work out the normals, and the tangents from the uvs |
| `triangleCount()`, `getBounds()` (`bounds.center()`, `bounds.extents()`, and its `min`, `max` and `empty`), `valid()` | What the mesh is |
| `clear()` | Empties every list |
| `vertices`, `normals`, `uvs`, `indices` | Its lists, three indices a triangle |

A mesh is its lists, which you may read and fill yourself as well as with the calls above: each vertex's position;
the indices, three a triangle, into the positions; and the normals, uvs and tangents (where the table above has
them), one a vertex or none at all (the calls that work them out fill them). A tangent's `w` is the sign of its
bitangent.

`valid()` says whether the lists agree: each per-vertex list empty or as long as the positions, every index in range,
every point finite.

Welding joins only vertices whose normals, uvs and tangents are equal as well as their positions, so tiles added one
by one (each with uvs from 0 to 1) never weld. A navigation mesh needs no weld: it joins triangles where their corners
meet ([A grid with blocked cells](navigation.md#a-grid-with-blocked-cells)).

A triangle's front is the side from which its corners go counterclockwise. Three.js and PixiJS 3D draw the mesh as it
is. For Babylon.js, read each triangle's indices backwards, and keep its normals as they are.

## The mesh as a collider

A mesh collider is a static body's shape: dynamic and kinematic bodies don't collide with one. Set it again whenever
the mesh changes, or clear it.

- Give the entity a static `Physics3D.Body`. Without one everything falls through the mesh, and the console says so.
- `PurrMeshCollider.set(entity, mesh)` sets it (`set(entity, vertices, indices)` from your own lists), and
  `PurrMeshCollider.clear(entity)` removes it.
