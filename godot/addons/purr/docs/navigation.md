<!-- Written by the framework's docs tool from its shared page navigation.md: edit that page and write it again, not this file. -->

# Navigation

Simulated code finds paths over walkable ground: the shortest path between two points, the nearest walkable point, and
whether a straight walk along the ground is blocked. Every machine gets the same path, to the bit.

The ground is the navigation mesh you bake in your editor, or [what your code gives](#ground-your-code-gives). An
[agent](#an-agent) walks it for you.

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

A search costs far more than a step. With many walkers, use agents, which search only when they have to.

## An agent

A **PurrNavigationAgent3D** tells its node the way, as Godot's `NavigationAgent3D` does, with the same names: you give it a
target, it gives the next point, and your code moves the body there.

Add one right under a simulated node.

```gdscript
class_name Chaser
extends SimulatedCharacterBody3D

@export var target: Node3D
@export var speed := 4.0

@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D

var bites := 0


#@simulate
func _chase(_delta: float) -> void:
	if target == null:
		return
	agent.target_position = target.position
	if agent.is_navigation_finished():
		return
	velocity = position.direction_to(agent.get_next_path_position()) * speed
	move_and_slide()


#@on(agent.target_reached)
func _bite() -> void:
	bites += 1
```

- **The path is there in the tick you set the target.** `navigation_layers` are the regions it walks.
- **Its signals** are handled with `#@on(agent.target_reached)`, and as well `navigation_finished`, `path_changed`,
  `waypoint_reached` and `link_reached`, whose handlers take `details` ([a leap](#jumps-and-ladders)), and `velocity_computed`,
  by which agents [go around each other](#going-around-each-other).

- **It crosses [links](#jumps-and-ladders)**: a jump, a ladder or a drop between two pieces of ground.
- **A HUD or an animation reads it** on any machine as simulated code does. To send it somewhere from there, send a
  [command](commands.md).
- **A crowd sent to one spot doesn't settle there.** It pushes and circles, so send each agent to a place of its own.

### Going around each other

Tick **Avoidance Enabled** on the agents, as on Godot's own. It's off at first. Your code sets the velocity each wants, gets
back one that takes it around the others, and moves the body by that:

```gdscript
class_name Guest
extends SimulatedCharacterBody3D

@export var seat := Vector3(8.0, 0.0, 8.0)
@export var speed := 3.0

@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D


#@simulate
func _walk(_delta: float) -> void:
	agent.target_position = seat
	agent.velocity = position.direction_to(agent.get_next_path_position()) * speed


#@on(agent.velocity_computed)
func _on_velocity_computed(safe_velocity: Vector3) -> void:
	velocity = safe_velocity
	move_and_slide()
```

- **The second function runs in the same tick**, and can do all that a `#@simulate` one can. With Avoidance Enabled off it runs
  too, with the velocity you set, so ticking it or not changes no code.
- **`avoidance_priority`**, from 0 to 1, is how much one matters. It goes around those that matter as much or more, and
  straight on past the others.
- **Use 3D Avoidance** is for what flies. Agents with it and agents without it don't mind each other.
- **Where other code moves a node** (a knockback, a dash), `agent.set_velocity_forced(velocity)` tells the other agents how it
  goes.

### Doors and crates

Agents go around Godot's own **NavigationObstacle3D**. Put one under a crate, a door or a truck, and give it a **Radius** or
**Vertices**. It goes where that node goes, also under one your code spawns.

- **What stands** cuts a hole in the ground, and every path goes round that: tick **Affect Navigation Mesh**.
- **What moves about** is gone around as agents come near: leave **Avoidance Enabled** on, and set the obstacle's velocity as
  you move it. The agents need Avoidance Enabled too.

A door:

```gdscript
class_name Door
extends SimulatedIdentity

var open := false

@onready var block: NavigationObstacle3D = $NavigationObstacle3D


#@command @sender
func toggle(_sender: int) -> void:
	open = not open


#@simulate
func _shut(_delta: float) -> void:
	block.affect_navigation_mesh = not open
```

- **While it's shut**, an agent takes another way, or waits at the door if there is none. It goes on by itself as it opens.
- **Bake the region with Affect Navigation Mesh off.** A hole that was baked stays there when the door opens.
- **Holes keep agents off** by the radius the region was baked for. **Carve Navigation Mesh** cuts just the obstacle's outline.
- **`time_horizon_obstacles`** is how many seconds before an agent would touch an obstacle it starts to go around it: 0, as
  Godot has it, is only as it touches. Try 1.
- **Your code can give anything one**, with the same settings:
  `var shape := Navigation.Obstacle.new()`, `shape.radius = 1.0`, then `Navigation.set_obstacle(self, shape)`.
  `Navigation.remove_obstacle(self)` takes it away.
- **A bridge or a gate can be a region of its own**: `gate.enabled = false` on its NavigationRegion3D shuts it.
- **An obstacle on an agent's own node** is only for the others, while Godot's own agents are pushed by theirs. Leave its Affect
  Navigation Mesh off, as the hole would be under the agent too.

### Jumps and ladders

A **NavigationLink3D** leads from one piece of ground to another: a ladder, a jump, a drop, a plank. Put one in the scene as
for Godot's own agents, both ends on the ground. Paths go over it, and an agent that walks to each next corner crosses it
like any other stretch. To have it leap instead:

```gdscript
class_name Jumper
extends SimulatedCharacterBody3D

@export var goal := Vector3(8.0, 0.0, 8.0)
@export var speed := 4.0

var leaping := false

@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D


#@simulate
func _run(delta: float) -> void:
	agent.target_position = goal
	if leaping:
		velocity += get_gravity() * delta
	elif agent.is_navigation_finished():
		return
	else:
		velocity = position.direction_to(agent.get_next_path_position()) * speed
	move_and_slide()
	leaping = leaping and not is_on_floor()


#@on(agent.link_reached)
func _leap(details: Dictionary) -> void:
	velocity = (details.link_exit_position - position) / 0.8 - get_gravity() * 0.4     # there in 0.8 seconds
	leaping = true
```

- **`link_reached` comes once**, where the agent gets to the link, and the leap starts in the next tick.
- **`details.owner`** is the NavigationLink3D. Compare it to tell a ladder from a jump: `details.owner == $"../Ladder"`, or by its
  `navigation_layers`.
- **Bidirectional off** makes it a drop, which nobody comes back up.
- **`$Bridge.enabled = false`** shuts one. Who's on it goes on, and the others take another way, or wait where theirs ends.
- **Each end joins the nearest ground** within a meter, the project's **Default Link Connection Radius**. The Output panel says
  where one joins none.
- **To keep some off it**, give it Navigation Layers of its own. A **Travel Cost** of 3 makes a meter of it cost as much as 3 on
  the ground.
- **Your code can give anything a list of them**, with the same settings: `var up := Navigation.Link.new()`,
  `up.end_position = Vector3(0, 3, 1)`, then `Navigation.set_links(self, [up])`. A new list takes the place of the last one, and
  an empty one takes them away.

## Ground your code gives

A level made in code, a raft or a lift gives its own ground to walk. Agents walk it, and `Navigation.find_path` finds paths
over it. It moves and turns with its object, and goes when that is destroyed.

```gdscript
class_name Raft
extends SimulatedIdentity


#@on(spawned)
func _build() -> void:
	var floor := Geometry.MeshData.new()
	floor.add_grid(Vector3.ZERO, Vector2(10.0, 4.0), Vector2i.ONE)
	Navigation.set_ground(self, Navigation.NavMesh.from_mesh(floor))
```

Its points are the object's own, so the mesh above lies round the raft wherever that is. Give it another mesh to change it, and
an empty one to take it away. For what a mesh is made of, see [Procedural geometry](geometry.md).

Holes that [obstacles](#doors-and-crates) cut keep agents half a metre off. For wider ones say their radius as you give the
ground: `Navigation.set_ground(self, nav, 1.0)`.

## A navigation mesh of your own

To ask one mesh and no other ground, keep a `Navigation.NavMesh` in a field and query that. Up is +Y, and the triangles face
up.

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
