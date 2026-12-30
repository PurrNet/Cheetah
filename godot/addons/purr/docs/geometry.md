<!-- Written by the framework's docs tool from its shared page geometry.md: edit that page and write it again, not this file. -->

# Procedural geometry

`Geometry.Mesh` builds a mesh in simulated code: boxes, spheres, cylinders and height grids added together, close
points welded, normals and tangents worked out. It is the match's own math, so a mesh made from the match's values
has the same bits on every machine. Hand it to a mesh collider to make it the ground, or to
`Navigation.NavMesh` to walk AI over it (see [Navigation](navigation.md)).

```gdscript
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

A grid of 8 by 8 cells has 9 by 9 corners: its heights are one a corner, a row along x, then the next along z (or
none, for flat ground).

## What a mesh has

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

A mesh is its lists, which you may read and fill yourself as well as with the calls above: each vertex's position;
the indices, three a triangle, into the positions; and the normals, uvs and tangents (where the table above has
them), one a vertex or none at all (the calls that work them out fill them). A tangent's `w` is the sign of its
bitangent. `Valid()` says whether the lists agree: each per-vertex list empty or as long as the positions, every
index in range, every point finite.

Welding joins only vertices whose normals, uvs and tangents are equal as well as their positions, so tiles added one
by one (each with uvs from 0 to 1) never weld. A navigation mesh needs no weld: it joins triangles where their corners
meet ([A grid with blocked cells](navigation.md#a-grid-with-blocked-cells)).

A triangle's front is the side from which its corners go counterclockwise.

The engine draws the clockwise side as the front: to draw the mesh on this machine, read each triangle's indices
backwards. Don't turn the mesh over for this: that turns its normals too, and it's lit from the wrong side.

## The mesh as a collider

Only a static body can have a mesh collider. Dynamic and kinematic bodies collide with it. Set it again whenever the
mesh changes, or clear it.

- Put the script on a `StaticBody3D`. On a plain `Node3D` the mesh has no body, so everything falls through it, and the
  Output panel says so.
- `PurrMeshCollider.set_mesh(node, mesh)` sets it on a `StaticBody3D` (`set_triangles(node, vertices, indices)` from
  your own lists), and `PurrMeshCollider.clear(node)` removes it.
- To spawn pieces of ground, make a scene with a `SimulatedIdentity` root, a `StaticBody3D` child and a
  `SimulatedComponent` child, and set the mesh from a `SimulatedSystem` function with `#@simulate @before(Stages.PHYSICS)`
  above it.
