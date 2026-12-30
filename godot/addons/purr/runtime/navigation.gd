## Finds paths, nearest points and what stops a straight walk with the same result on every machine: over the
## [NavigationRegion3D]s baked in the match's scenes and the ground code gives a node ([method set_ground]), by
## [method find_path], or over one navigation mesh simulated code makes ([constant NavMesh]).
class_name Navigation
extends RefCounted

const _Only = preload("res://addons/purr/runtime/simulated_only.gd")

enum PathStatus {
	COMPLETE = 0,
	PARTIAL = 1,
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

## The path from [param from] to [param to] over the [NavigationRegion3D]s baked in the match's scenes and the ground
## [method set_ground] gave its nodes, written into [param corners]: both ends are in it, each at the nearest walkable point. [constant PathStatus.PARTIAL] leads as near as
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
	var vertices: Array[Vector3] = []
	var indices: Array[int] = []
	var areas: Array[int] = []
	var costs: Array[float] = []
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
