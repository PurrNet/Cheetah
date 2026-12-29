<!-- Written by the framework's docs tool from its shared page navigation.md: edit that page and write it again, not this file. -->

# Navigation

Simulated code finds paths over walkable ground: the shortest path between two points, the nearest walkable point, and
whether a straight walk along the ground is blocked. Every machine gets the same path, to the bit.

The ground is the navigation mesh you bake in your editor, or, for a level made in code,
[triangles your code gives](#a-navigation-mesh-made-in-code).

## The ground you bake

Bake it as for Godot's own agents: a **NavigationRegion3D** with **Bake NavigationMesh** pressed, and the scene saved. Then
ask from any simulated code. There is nothing to add to the scene.

```gdscript
class_name Guard
extends SimulatedIdentity

var goal := Vector3(8.0, 0.0, 8.0)
var speed := 3.0
var cut_off := false


#@simulate
func _walk(delta: float) -> void:
	var corners: Array[Vector3] = []
	cut_off = Navigation.find_path(position, goal, corners) != Navigation.PathStatus.COMPLETE
	for corner in corners:
		if position.distance_to(corner) < 0.05:     # it stands there already
			continue
		position = position.move_toward(corner, speed * delta)
		break
```

| Call | Gives |
|---|---|
| `Navigation.find_path(from, to, corners)` | The path's corners in `corners`, and `Navigation.PathStatus`: `COMPLETE`; `PARTIAL`, as near as it gets; or `INVALID`, with no ground to walk |
| `Navigation.nearest(point)` | `found`, `false` with no ground, and `point`, the nearest walkable one |
| `Navigation.raycast(from, to)` | `hit`, true when the walk leaves the ground, and `point`, where it does |

Each takes a mask of navigation layers last, to walk only the regions on them: `1 << 1` is layer 2. Travel and enter costs
count as they do for Godot's agents. For a larger agent, bake a region with its radius on a layer of its own.

A search costs far more than a step. With many walkers, keep the corners in a field, and ask again when the goal has moved.

What it doesn't do yet:

- **The ground is as it was baked.** An obstacle or a new wall doesn't cut into it while the match plays.
- **Links aren't walked**: a jump, a ladder or a door between two pieces of ground.
- **Nothing walks by itself or steers round others.** Your code follows the corners.

## A navigation mesh made in code

A level made in code gives its walkable triangles itself, to a `Navigation.NavMesh`. Up is +Y, and the triangles face up.
Build one from a mesh (see [Procedural geometry](geometry.md)), keep it in a field, and query it each tick.

The first corner is the start projected onto the mesh. On open ground a direct path usually
has just two corners, the start and the goal. A turn can lie on a tile edge, and adjacent corners
can coincide. Skip points already within reach. If none remain, stay put. On a partial path the
last point is reachable even though the goal is beyond it.

```gdscript
class_name Walker
extends SimulatedIdentity

var nav: Navigation.NavMesh
var goal := Vector3(8.0, 0.0, 8.0)
var next_corner := Vector3.ZERO
var blocked := false


#@on(early_spawned)
func _build_nav() -> void:
	var ground := Geometry.MeshData.new()
	ground.add_grid(Vector3.ZERO, Vector2(20.0, 20.0), Vector2i(8, 8))
	nav = Navigation.NavMesh.from_mesh(ground)          # built and ready


#@simulate
func _walk(_delta: float) -> void:
	var corners: Array[Vector3] = []
	var status := nav.find_path(position, goal, corners)
	next_corner = position
	if status != Navigation.PathStatus.INVALID:
		for i in range(corners.size()):
			if position.distance_to(corners[i]) <= 0.01:
				continue
			next_corner = corners[i]
			break

	blocked = nav.raycast(position, goal).hit
	var near := nav.nearest(goal)
	if near.found:
		goal = near.point
```

Godot's own `NavigationAgent3D` and `NavigationServer3D` stay outside simulated code.

## What it answers

| Call | Gives |
|---|---|
| `Navigation.NavMesh.from_mesh(mesh)` | A navigation mesh built from a `Geometry.MeshData`, ready to ask |
| `nav.find_path(from, to, corners)` | The path's corners in `corners`, and `Navigation.PathStatus`: `COMPLETE`; `PARTIAL`, as near as it gets; or `INVALID` |
| `nav.nearest(point)` | `found`, `triangle` (`-1` if none), and `point`, the nearest walkable one |
| `nav.raycast(from, to)` | `hit`, true when the walk leaves the walkable surface, and `point`, where it stops |
| `nav.triangle_count()` | How many triangles it has |
| `nav.build()` | Builds it again after you change its lists (`true` when the triangles are valid) |

A path starts and ends at the walkable points nearest to the two you give.

## A grid with blocked cells

A floor of open cells and walls, as in a maze or a tile game: put a tile in each open cell and leave the blocked ones
out. A navigation mesh needs no weld: it joins triangles where their corners meet, so paths cross from tile to tile
and go around the gaps.

```gdscript
class_name MazeNav
extends SimulatedIdentity

var nav: Navigation.NavMesh
var reached := false
var turns := 0


#@on(early_spawned)
func _build_nav() -> void:
	var floor := Geometry.MeshData.new()
	for z in 5:
		for x in 5:
			if x != 2 or z == 4:   # a wall along x = 2, with a gap at the far end
				floor.add_grid(Vector3(x + 0.5, 0.0, z + 0.5), Vector2.ONE, Vector2i.ONE)   # a 1 by 1 tile
	nav = Navigation.NavMesh.from_mesh(floor)


# From one side of the wall to the other: COMPLETE, around the wall through the gap
#@simulate
func _plan(_delta: float) -> void:
	var corners: Array[Vector3] = []
	reached = nav.find_path(Vector3(0.5, 0.0, 0.5), Vector3(4.5, 0.0, 0.5), corners) == Navigation.PathStatus.COMPLETE
	turns = corners.size()
```

## Areas and costs

Each triangle has an area, `0` to `31`, and each area a cost (at least `1`). A path prefers cheap ground: a road at
cost `1` beside mud at cost `4`. Set the navigation mesh's `areas` (one a triangle) and `costs` (one an area), then
build it again.

Every call above also takes a **mask** of the areas it may use, `1 << area` for each:

```gdscript
var roads_only := 1 << 0
nav.find_path(from, to, corners, roads_only)
```

The mask comes last.

A goal inside an area the mask leaves out is moved to the nearest allowed triangle, and the path is `Complete` to
that border. A path is `Partial` when the goal is on allowed ground that can't be reached: two rooms of area `0` with a
locked doorway of another area between them.
