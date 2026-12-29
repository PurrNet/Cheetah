class_name Probe2D
extends SimulatedAnimatableBody2D

# Test-only: the rig's queries (rig2d.tscn), each tick, which play_physics2d.gd reads: a ray down at the crate, one at
# the TileMapLayer's platform, one with a mask of layer 2 (which nothing is on), a rectangle cast down onto the floor
# and a circle around the crate at rest. And what the player's camera shows: the rig's Camera2D, moved, turned and zoomed

var crate_top := 0.0
var tile_top := 0.0
var blind := true
var up := 0.0
var dropped := -1.0
var crowd := -1
var eye := Vector3.ZERO
var above := Vector3.ZERO
var tall := 0.0
var shape := 0.0
var flat := false


#@simulate
func _step(_delta: float) -> void:
	# Keep parity with the unscaled twin while making the riders and platforms wait for the match's step.
	Match.time_scale = 1.0
	var seen := PlayerCamera.of(1)
	eye = seen.position
	above = seen.rotation * Vector3.UP
	tall = seen.size
	shape = seen.aspect
	flat = seen.orthographic
	var space := get_world_2d().direct_space_state
	var down := space.intersect_ray(PhysicsRayQueryParameters2D.create(Vector2(-300.0, -1000.0), Vector2(-300.0, 1000.0)))
	if down:
		crate_top = down.position.y
		up = -down.normal.y
	var tile := space.intersect_ray(PhysicsRayQueryParameters2D.create(Vector2(332.0, -1000.0), Vector2(332.0, 1000.0)))
	if tile:
		tile_top = tile.position.y
	var masked := space.intersect_ray(PhysicsRayQueryParameters2D.create(Vector2(-300.0, -1000.0), Vector2(-300.0, 1000.0), 2))
	blind = not masked.is_empty()
	var fall := PhysicsShapeQueryParameters2D.new()
	fall.shape = RectangleShape2D.new()
	fall.transform = Transform2D(0.0, Vector2(1000.0, -500.0))
	fall.motion = Vector2(0.0, 1000.0)
	var moved := space.cast_motion(fall)
	dropped = moved[0]
	var ring := CircleShape2D.new()
	ring.radius = 60.0
	var around := PhysicsShapeQueryParameters2D.new()
	around.shape = ring
	around.transform = Transform2D(0.0, Vector2(-300.0, -52.0))
	var found := space.intersect_shape(around)
	crowd = 0
	for f in found:
		crowd += 1
