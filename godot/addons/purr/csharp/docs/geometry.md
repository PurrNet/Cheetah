<!-- Written by the framework's docs tool from its shared page geometry.md: edit that page and write it again, not this file. -->

# Procedural geometry

`Geometry.Mesh` builds a mesh in simulated code: boxes, spheres, cylinders and height grids added together, close
points welded, normals and tangents worked out. It is the match's own math, so a mesh made from the match's values
has the same bits on every machine. Hand it to a mesh collider to make it the ground, or to
`Navigation.NavMesh` to walk AI over it (see [Navigation](navigation.md)).

```csharp
using System.Collections.Generic;

public partial class Island : SimulatedStaticBody3D
{
    public int Triangles;
    public Vector3 Middle;

    [On<Events.EarlySpawned>]
    void Prepare() => AddComponent(new PurrMeshCollider());

    [On<Events.Spawned>]
    void Build(PurrMeshCollider collider)
    {
        var heights = new List<float>();
        for (int z = 0; z <= 8; z++)
            for (int x = 0; x <= 8; x++)
                heights.Add(0.25f * (x + z));

        var mesh = new Geometry.Mesh();
        mesh.AddGrid(Vector3.Zero, new Vector2(16f, 16f), new Vector2I(8, 8), heights);
        mesh.AddCylinder(new Vector3(0f, 2f, 0f), 1.5f, 2f, 8);
        mesh.Weld(0.001f);
        mesh.RecalculateNormals();

        Triangles = mesh.TriangleCount();
        Middle = mesh.GetBounds().Center();
        collider.Set(mesh);
    }
}
```

A grid of 8 by 8 cells has 9 by 9 corners: its heights are one a corner, a row along x, then the next along z (or
none, for flat ground).

## What a mesh has

| Member | What it does |
|---|---|
| `AddBox(center, size)`, `AddSphere(center, radius, segments, rings)`, `AddCylinder(center, radius, height, segments)`, `AddGrid(center, size, cells, heights)` | Add a shape (`false`, and nothing added, for a size below zero or too many segments) |
| `Append(other)` | Adds another mesh's triangles |
| `Transform(offset, rotation, scale)` | Moves, turns and scales every vertex |
| `Weld(tolerance)` | Makes vertices closer than `tolerance` one, and gives how many went |
| `FlipWinding()` | Turns every triangle and normal over |
| `RecalculateNormals()`, `RecalculateTangents()` | Work out the normals, and the tangents from the uvs |
| `TriangleCount()`, `GetBounds()` (`bounds.Center()`, `bounds.Extents()`, and its `Min`, `Max` and `Empty`), `Valid()` | What the mesh is |
| `Clear()` | Empties every list |
| `Vertices`, `Normals`, `Tangents`, `Uvs`, `Indices` | Its lists, three indices a triangle |

A mesh is its lists, which you may read and fill yourself as well as with the calls above: each vertex's position;
the indices, three a triangle, into the positions; and the normals, uvs and tangents (where the table above has
them), one a vertex or none at all (the calls that work them out fill them). A tangent's `w` is the sign of its
bitangent. `Valid()` says whether the lists agree: each per-vertex list empty or as long as the positions, every
index in range, every point finite.

`RecalculateTangents()` works the tangents out from the normals and the uvs, and gives `false` without them.

Welding joins only vertices whose normals, uvs and tangents are equal as well as their positions, so tiles added one
by one (each with uvs from 0 to 1) never weld. A navigation mesh needs no weld: it joins triangles where their corners
meet ([A grid with blocked cells](navigation.md#a-grid-with-blocked-cells)).

A triangle's front is the side from which its corners go counterclockwise.

The engine draws the clockwise side as the front: to draw the mesh on this machine, read each triangle's indices
backwards. Don't turn the mesh over for this: that turns its normals too, and it's lit from the wrong side.

## The mesh as a collider

Only a static body can have a mesh collider. Dynamic and kinematic bodies collide with it. Set it again whenever the
mesh changes, or clear it.

- Put the script on a `StaticBody3D` in your scene and extend `SimulatedStaticBody3D`. Add a `PurrMeshCollider` in
  `EarlySpawned`, take it as a parameter in a later method, and call `Set(mesh)` on it (or `Set(vertices, indices)`).
  `Clear()` removes the shape.
