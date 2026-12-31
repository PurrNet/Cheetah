## Finds paths, nearest points and what stops a straight walk with the same result on every machine: over the
## [NavigationRegion3D]s baked in the match's scenes and the ground code gives a node ([method set_ground]), by
## [method find_path], or over one navigation mesh simulated code makes ([constant NavMesh]).
class_name Navigation
extends RefCounted

const _Only = preload("res://addons/purr/runtime/simulated_only.gd")

## How far a path goes.
enum PathStatus {
	## All the way to the end.
	COMPLETE = 0,
	## To the nearest point that can be walked to, as the end can't be.
	PARTIAL = 1,
	## Nowhere: there is no ground to walk on.
	INVALID = 2,
}

## Result of [method NavMesh.raycast].
const Hit = _Hit
# (the class itself is _Hit: Godot refuses an inner class named like a game's own class_name)
class _Hit extends RefCounted:
	## True when the ray left the walkable surface before reaching the target.
	var hit: bool = false
	## Where the ray hit the walkable boundary (or the target if clear).
	var point: Vector3 = Vector3.ZERO

## Result of [method NavMesh.nearest].
const NearestPoint = _NearestPoint
# (the class itself is _NearestPoint: Godot refuses an inner class named like a game's own class_name)
class _NearestPoint extends RefCounted:
	## True when a walkable triangle was found.
	var found: bool = false
	## Triangle index on the NavMesh, or -1 if none. [method Navigation.nearest] finds a point over every region, and has none.
	var triangle: int = -1
	## Closest point on the walkable surface.
	var point: Vector3 = Vector3.ZERO

## Gives [param node] ground that simulated code made, which [PurrNavigationAgent3D]s and [method find_path] walk as they do
## a baked [NavigationRegion3D], from the next tick on: [code]Navigation.set_ground(self, Navigation.NavMesh.from_mesh(floor))[/code].
## It moves and turns with the node, and goes with it. A mesh with no triangles takes away what the node had. [param radius]: how
## wide those are who walk it, from their middle, by which the hole that a [NavigationObstacle3D] cuts is wider than it.
static func set_ground(_node: Node3D, _mesh: _NavMesh, _radius: float = 0.5) -> void:
	_Only.say("Navigation.set_ground")

## What [method set_obstacle] gives a node, with the members of a [NavigationObstacle3D] and its defaults:
## [codeblock]
## var shape := Navigation.Obstacle.new()
## shape.radius = 1.0
## shape.affect_navigation_mesh = true
## Navigation.set_obstacle(self, shape)
## [/codeblock]
const Obstacle = _Obstacle
# (the class itself is _Obstacle: Godot refuses an inner class named like a game's own class_name)
class _Obstacle extends RefCounted:
	## How wide it is, from its middle. 0 for none.
	var radius: float = 0.0
	## How tall it is, from where it stands up. Agents above or below it don't go around it.
	var height: float = 1.0
	## The corners of an outline around the node's place, three or more, which turns with it. The order they go round in says
	## whether agents are kept out of it or in, as a NavigationObstacle3D's: turn it round for the other.
	var vertices: Array[Vector3] = []
	## How fast it goes, for the agents that go around it. At 0 the match goes by how its node moves.
	var velocity: Vector3 = Vector3.ZERO
	## Whether agents go around it.
	var avoidance_enabled: bool = true
	## The avoidance layers it's on: agents whose avoidance mask has one of them go around it.
	var avoidance_layers: int = 1
	## Whether it's gone around by the agents that avoid in 3D, and by no other. Only its radius counts for them.
	var use_3d_avoidance: bool = false
	## Whether it cuts a hole in the ground, which every path goes round, as long as it's there.
	var affect_navigation_mesh: bool = false
	## Whether that hole is as large as the obstacle, and not wider by the radius of those who walk the ground.
	var carve_navigation_mesh: bool = false

## Puts an obstacle on [param node], as a [NavigationObstacle3D] under it would be, or changes the one it was given. It moves
## with the node and goes with it.
static func set_obstacle(_node: Node3D, _shape: _Obstacle) -> void:
	_Only.say("Navigation.set_obstacle")

## Takes away the obstacle that [method set_obstacle] gave [param node]: the ground under it is walked again.
static func remove_obstacle(_node: Node3D) -> void:
	_Only.say("Navigation.remove_obstacle")

## One of the links that [method set_links] gives a node, with the members of a [NavigationLink3D] and its defaults:
## [codeblock]
## var jump := Navigation.Link.new()
## jump.start_position = Vector3(0, 0, 1)
## jump.end_position = Vector3(0, 0, -4)
## Navigation.set_links(self, [jump])
## [/codeblock]
const Link = _Link
# (the class itself is _Link: Godot refuses an inner class named like a game's own class_name)
class _Link extends RefCounted:
	## Whether paths may lead over it.
	var enabled: bool = true
	## Whether it's gone over from its end to its start too.
	var bidirectional: bool = true
	## Who may go over it: agents that have one of these navigation layers.
	var navigation_layers: int = 1
	## Where it begins, from the node's own place, which it turns with. It joins the nearest ground within the project's Default Link
	## Connection Radius.
	var start_position: Vector3 = Vector3.ZERO
	## Where it leads, from the node's own place.
	var end_position: Vector3 = Vector3.ZERO
	## What going into it costs a path, in meters of walking.
	var enter_cost: float = 0.0
	## What each meter of it costs, against 1 for one of plain ground.
	var travel_cost: float = 1.0

## Gives [param node] the ways [param links] from one place on the ground to another: jumps, ladders, teleporters. Paths and
## [PurrNavigationAgent3D]s go over them as over a [NavigationLink3D] in the scene. They're in place of those it was given before, move with the
## node and go with it. An empty list takes them away.
static func set_links(_node: Node3D, _links: Array[_Link]) -> void:
	_Only.say("Navigation.set_links")

## The path from [param from] to [param to] over the [NavigationRegion3D]s baked in the match's scenes, the [NavigationLink3D]s
## between them and the ground [method set_ground] gave its nodes, written into [param corners]: both ends are in it, each at the nearest walkable point. [constant PathStatus.PARTIAL] leads as near as
## can be walked. [param mask]: the navigation layers it may walk ([code]1 << 1[/code] is layer 2), -1 for all.
static func find_path(_from: Vector3, _to: Vector3, _corners: Array[Vector3], _mask: int = -1) -> PathStatus:
	_Only.say("Navigation.find_path")
	return PathStatus.INVALID

## Whether something stops a straight walk along the ground from [param from] to [param to], and where: the edge of what's
## walkable, or [param to] where nothing does.
static func raycast(_from: Vector3, _to: Vector3, _mask: int = -1) -> _Hit:
	_Only.say("Navigation.raycast")
	return _Hit.new()

## The walkable point nearest [param point]. [member NearestPoint.found] is false where the match has no baked ground to walk.
static func nearest(_point: Vector3, _mask: int = -1) -> _NearestPoint:
	_Only.say("Navigation.nearest")
	return _NearestPoint.new()

## A navigation mesh of triangles. Up is +Y and triangles face up.
const NavMesh = _NavMesh
# (the class itself is _NavMesh: Godot refuses an inner class named like a game's own class_name)
class _NavMesh extends RefCounted:
	## The points of the ground.
	var vertices: Array[Vector3] = []
	## The triangles, as three indices into [member vertices] each.
	var indices: Array[int] = []
	## Each triangle's area, from 0 to 31. Empty means they are all 0.
	var areas: Array[int] = []
	## What a meter costs in each area, 1 or more. Paths avoid areas that cost more. Empty means they all cost 1.
	var costs: Array[float] = []
	## Whether [method build] has run, so paths can be found.
	var built: bool = false

	## Builds a NavMesh from a [Geometry.MeshData] surface.
	static func from_mesh(_mesh: Geometry.MeshData) -> _NavMesh:
		_Only.say("Navigation.NavMesh.from_mesh")
		return new()

	## Number of triangles in the mesh.
	func triangle_count() -> int:
		return indices.size() / 3

	## Prepares the mesh for queries. Returns false if its triangles are invalid.
	func build() -> bool:
		_Only.say("Navigation.NavMesh.build")
		return false

	## Nearest point on a walkable triangle matching [param mask] (-1 matches every area).
	func nearest(_point: Vector3, _mask: int = -1) -> _NearestPoint:
		_Only.say("Navigation.NavMesh.nearest")
		return _NearestPoint.new()

	## Finds the shortest path from [param from] to [param to] and writes it into [param corners].
	func find_path(_from: Vector3, _to: Vector3, _corners: Array[Vector3], _mask: int = -1) -> PathStatus:
		_Only.say("Navigation.NavMesh.find_path")
		return PathStatus.INVALID

	## Casts a ray along the walkable surface from [param from] to [param to].
	func raycast(_from: Vector3, _to: Vector3, _mask: int = -1) -> _Hit:
		_Only.say("Navigation.NavMesh.raycast")
		return _Hit.new()
