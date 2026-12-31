class_name RigAsker
extends SimulatedIdentity

# Test-only: asks the NavigationRegion3Ds of the match (rig.tscn), once its island is there and its ferry stands. What it was
# told is kept for play_navigation.gd to look at

const DRY := ~(1 << 3)

@export var from: PackedVector3Array
@export var to: PackedVector3Array
@export var ferry: RigFerry
@export var island: PackedScene
@export var door: Node3D   # moved all the time: no ground is under it, and what nothing moves stays one with the ground around it
@export var pier: Node3D   # a short way past the toll, until it's freed
var ticks := 0
var early := -1   # the path as it spawned
# An answer each walk: over all layers, and out of the mud. Every path's corners are in one list, and where each ends in it
var statuses: Array[int] = []
var corners: Array[Vector3] = []
var ends: Array[int] = []
var dry_statuses: Array[int] = []
var dry_corners: Array[Vector3] = []
var dry_ends: Array[int] = []
var blocked: Array[bool] = []
var stops: Array[Vector3] = []
var near: Array[Vector3] = []
var found := 0
var on_island := -1
var island_corners: Array[Vector3] = []
var on_ferry := -1
var ferry_corners: Array[Vector3] = []
var ferry_stop := Vector3.ZERO
var ferry_at := Vector3.ZERO
var toll_corners: Array[Vector3] = []
var pier_corners: Array[Vector3] = []
var none := true


#@on(early_spawned)
func _begin() -> void:
	var path: Array[Vector3] = []
	early = int(Navigation.find_path(from[0], to[0], path))


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	door.position.y += 0.1
	if ticks == 1:
		var made := island.instantiate() as RigIsland
		made.position = Vector3(100, 5, 40)
		made.rotation = Vector3(0, deg_to_rad(70), 0)
		get_parent().add_child(made)
	if ticks == 20:
		Navigation.find_path(Vector3(-59, 0, 1), Vector3(-55, 0, 1), pier_corners)
		pier.queue_free()
	if ticks != 40:
		return
	var path: Array[Vector3] = []
	for i in from.size():
		statuses.append(int(Navigation.find_path(from[i], to[i], path)))
		corners.append_array(path)
		ends.append(corners.size())
		dry_statuses.append(int(Navigation.find_path(from[i], to[i], path, DRY)))
		dry_corners.append_array(path)
		dry_ends.append(dry_corners.size())
		var ray := Navigation.raycast(from[i], to[i])
		blocked.append(ray.hit)
		stops.append(ray.point)
		var ground := Navigation.nearest(to[i] + Vector3.UP)
		near.append(ground.point)
		if ground.found:
			found += 1
	on_island = int(Navigation.find_path(Vector3(97, 5, 40), Vector3(103, 5, 40), island_corners))
	ferry_at = ferry.position
	on_ferry = int(Navigation.find_path(ferry_at + Vector3(-1, 1, 2), ferry_at + Vector3(1, 1, 8), ferry_corners))
	ferry_stop = Navigation.raycast(ferry_at + Vector3(0, 1, 5), ferry_at + Vector3(5, 1, 5)).point
	Navigation.find_path(Vector3(-59, 0, 1), Vector3(-55, 0, 1), toll_corners)
	none = Navigation.nearest(Vector3.ZERO, 1 << 9).found
