---
title: Procedural geometry
features: [geometry]
---

`Geometry.Mesh` builds a mesh in simulated code: boxes, spheres, cylinders and height grids added together, close
points welded, normals and tangents worked out. It is the match's own math, so a mesh made from the match's values
has the same bits on every machine. Hand it to a mesh collider to make it the ground, or to
`Navigation.NavMesh` to walk AI over it (see [Navigation](navigation.md)).

:::unreal
In Unreal it is `FMatchMesh`, with Z up and lengths in centimeters, and the ground is a Purr Body's.
:::

```csharp unity
using System.Collections.Generic;

public class Island : SimulatedIdentity
{
    public int triangles;
    public Vector3 middle;

    [On<Events.Spawned>]
    void Build()
    {
        var heights = new List<float>();
        for (int z = 0; z <= 8; z++)
            for (int x = 0; x <= 8; x++)
                heights.Add(0.25f * (x + z));

        var mesh = new Geometry.Mesh();
        mesh.AddGrid(Vector3.zero, new Vector2(16f, 16f), new Vector2Int(8, 8), heights);
        mesh.AddCylinder(new Vector3(0f, 2f, 0f), 1.5f, 2f, 8);
        mesh.Weld(0.001f);
        mesh.RecalculateNormals();

        triangles = mesh.TriangleCount();
        middle = mesh.GetBounds().Center();
        GetComponent<PurrMeshCollider>().Set(mesh);
    }
}
```

```gdscript godot file=island.gd
# On a StaticBody3D: that is the body the mesh collides as
class_name Island
extends SimulatedIdentity

var triangles := 0
var middle := Vector3.ZERO


#@on(early_spawned)
func _build() -> void:
	var heights: Array[float] = []
	for z in 9:
		for x in 9:
			heights.append(0.25 * (x + z))

	var mesh := Geometry.MeshData.new()
	mesh.add_grid(Vector3.ZERO, Vector2(16.0, 16.0), Vector2i(8, 8), heights)
	mesh.add_cylinder(Vector3(0.0, 2.0, 0.0), 1.5, 2.0, 8)
	mesh.weld(0.001)
	mesh.recalculate_normals()

	triangles = mesh.triangle_count()
	var bounds: Geometry.Bounds = mesh.get_bounds()
	middle = bounds.center()
	PurrMeshCollider.set_mesh(self, mesh)
```

```csharp godot-csharp file=Island.cs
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

```ts web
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

```cpp unreal
UCLASS()
class AIsland : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Triangles = 0;
	UPROPERTY() FVector Middle = FVector::ZeroVector;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;

	AIsland() { Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body")); }   // #include "PurrBody.h"

	ON(Spawned) void Build()
	{
		TArray<float> Heights;
		for (int32 Y = 0; Y <= 8; Y++)
		{
			for (int32 X = 0; X <= 8; X++) Heights.Add(25 * (X + Y));
		}

		FMatchMesh Mesh;
		Mesh.AddGrid(FVector::ZeroVector, FVector2D(1600, 1600), FIntPoint(8, 8), Heights);
		Mesh.AddCylinder(FVector(0, 0, 200), 150, 200, 8);
		Mesh.Weld(0.1f);
		Mesh.RecalculateNormals();

		Triangles = Mesh.TriangleCount();
		Middle = Mesh.GetBounds().GetCenter();
		Body->SetMesh(Mesh);
	}
};
```

A grid of 8 by 8 cells has 9 by 9 corners: its heights are one a corner, a row along x, then the next along z (or
none, for flat ground).

## What a mesh has

:::unity
| Member | What it does |
|---|---|
| `AddBox(center, size)`, `AddSphere(center, radius, segments, rings)`, `AddCylinder(center, radius, height, segments)`, `AddGrid(center, size, cells, heights)` | Add a shape (`false`, and nothing added, for a size below zero or too many segments) |
| `Append(other)` | Adds another mesh's triangles |
| `Transform(offset, rotation, scale)` | Moves, turns and scales every vertex |
| `Weld(tolerance)` | Makes vertices closer than `tolerance` one, and gives how many went |
| `FlipWinding()` | Turns every triangle and normal over |
| `RecalculateNormals()`, `RecalculateTangents()` | Work out the normals, and the tangents from the uvs |
| `TriangleCount()`, `GetBounds()` (`bounds.Center()`, `bounds.Extents()`, and its `min`, `max` and `empty`), `Valid()` | What the mesh is |
| `Clear()` | Empties every list |
| `vertices`, `normals`, `tangents`, `uvs`, `indices` | Its lists, three indices a triangle |
:::

:::godot-csharp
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
:::

:::godot
| Member | What it does |
|---|---|
| `add_box(center, size)`, `add_sphere(center, radius, segments, rings)`, `add_cylinder(center, radius, height, segments)`, `add_grid(center, size, cells, heights)` | Add a shape |
| `append(other)` | Adds another mesh's triangles |
| `transform(offset, rotation, scale)` | Moves, turns and scales every vertex |
| `weld(tolerance)` | Makes vertices closer than `tolerance` one |
| `flip_winding()` | Turns every triangle and normal over |
| `recalculate_normals()`, `recalculate_tangents()` | Work out the normals, and the tangents from the uvs |
| `triangle_count()`, `get_bounds()` (`bounds.center()`, `bounds.extents()`, and its `min`, `max` and `empty`), `valid()` | What the mesh is |
| `clear()` | Empties every list |
| `vertices`, `normals`, `tangents`, `uvs`, `indices` | Its lists, three indices a triangle |
:::

:::web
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
:::

:::unreal
| Member | What it does |
|---|---|
| `AddBox(Center, Size)`, `AddSphere(Center, Radius, Segments, Rings)`, `AddCylinder(Center, Radius, Height, Segments)`, `AddGrid(Center, Size, Cells, Heights)` | Add a shape (`false`, and nothing added, for a size below zero or too many segments) |
| `Append(Other)` | Adds another mesh's triangles |
| `Transform(Offset, Rotation, Scale)` | Moves, turns and scales every vertex |
| `Weld(Tolerance)` | Makes vertices closer than `Tolerance` one, and gives how many went |
| `FlipWinding()` | Turns every triangle and normal over |
| `RecalculateNormals()`, `RecalculateTangents()` | Work out the normals, and the tangents from the UVs |
| `TriangleCount()`, `GetBounds()` (an `FBox`), `IsValid()` | What the mesh is |
| `Clear()` | Empties every list |
| `Vertices`, `Normals`, `Tangents`, `UVs`, `Indices` | Its lists, three indices a triangle |
| `GetTriangles()` | The indices as Unreal draws them, for this machine's code |

In a Blueprint they are nodes under Cheetah > Match > Mesh.
:::

A mesh is its lists, which you may read and fill yourself as well as with the calls above: each vertex's position;
the indices, three a triangle, into the positions; and the normals, uvs and tangents (where the table above has
them), one a vertex or none at all (the calls that work them out fill them). A tangent's `w` is the sign of its
bitangent.

:::unity godot-csharp
`Valid()` says whether the lists agree: each per-vertex list empty or as long as the positions, every index in range,
every point finite.
:::

:::godot web
`valid()` says whether the lists agree: each per-vertex list empty or as long as the positions, every index in range,
every point finite.
:::

:::unreal
`IsValid()` says whether the lists agree: each per-vertex list empty or as long as the positions, every index in range,
every point finite.
:::

:::unity godot-csharp
`RecalculateTangents()` works the tangents out from the normals and the uvs, and gives `false` without them.
:::

Welding joins only vertices whose normals, uvs and tangents are equal as well as their positions, so tiles added one
by one (each with uvs from 0 to 1) never weld. A navigation mesh needs no weld: it joins triangles where their corners
meet ([A grid with blocked cells](navigation.md#a-grid-with-blocked-cells)).

:::unity
A triangle's front is the side from which its corners go clockwise, as it is in Unity: to draw the mesh on this
machine, give a Unity `Mesh` its lists as they are.
:::

:::godot godot-csharp
A triangle's front is the side from which its corners go counterclockwise. Godot draws the clockwise side as the front:
to draw the mesh on this machine, read each triangle's indices backwards, and keep its normals as they are.
:::

:::web
A triangle's front is the side from which its corners go counterclockwise. Three.js and PixiJS 3D draw the mesh as it
is. For Babylon.js, read each triangle's indices backwards, and keep its normals as they are.
:::

:::unreal
A triangle's front is the side from which its corners go clockwise. Unreal draws the counterclockwise side as the
front. In this machine's code, give what draws it `GetTriangles()`:

```cpp unreal fragment
Mesh->CreateMeshSection(0, Ground.Vertices, Ground.GetTriangles(), Ground.Normals, Ground.UVs, {}, {}, false);   // a Procedural Mesh Component, in Tick
```
:::

## The mesh as a collider

:::unity web unreal
A mesh collider is a static body's shape: dynamic and kinematic bodies don't collide with one. Set it again whenever
the mesh changes, or clear it.
:::

:::godot godot-csharp
Only a static body can have a mesh collider. Dynamic and kinematic bodies collide with it. Set it again whenever the
mesh changes, or clear it.
:::

:::unity
- Add a `PurrMeshCollider` to an object with no dynamic `PurrRigidbody`, and call `Set(mesh)` on it (or
  `Set(vertices, indices)`) from simulated code. `Clear()` removes the shape.
:::

:::godot-csharp
- Put the script on a `StaticBody3D` in your scene and extend `SimulatedStaticBody3D`. Add a `PurrMeshCollider` in
  `EarlySpawned`, take it as a parameter in a later method, and call `Set(mesh)` on it (or `Set(vertices, indices)`).
  `Clear()` removes the shape.
:::

:::godot
- Put the script on a `StaticBody3D`. On a plain `Node3D` the mesh has no body, so everything falls through it, and the
  Output panel says so.
- `PurrMeshCollider.set_mesh(node, mesh)` sets it on a `StaticBody3D` (`set_triangles(node, vertices, indices)` from
  your own lists), and `PurrMeshCollider.clear(node)` removes it.
- To spawn pieces of ground, make a scene with a `SimulatedIdentity` root, a `StaticBody3D` child and a
  `SimulatedComponent` child, and set the mesh from a `SimulatedSystem` function with `#@simulate @before(Stages.PHYSICS)`
  above it.
:::

:::web
- Give the entity a static `Physics3D.Body`. Without one everything falls through the mesh, and the console says so.
- `PurrMeshCollider.set(entity, mesh)` sets it (`set(entity, vertices, indices)` from your own lists), and
  `PurrMeshCollider.clear(entity)` removes it.
:::

:::unreal
- `Body->SetMesh(Mesh)` on the Actor's **Purr Body** sets it (`SetMesh(Vertices, Indices)` from your own lists), and
  `Body->ClearMesh()` removes it. The body is Static from then on.
:::
