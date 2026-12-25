class_name RayProbe
extends SimulatedIdentity

# Test-only: purr_godot_physics's rig (rig.tscn) casts rays down from it each tick, at the dumbbell's far sphere (a
# second sphere of one body, a part) and past the floor's edge, and play_physics.gd reads what they met.

var far_y := -100.0
var far_up := 0.0
var far_hit := false
var past_hit := true
var blind_hit := true
var lander_y := -100.0
var inside_y := -100.0
var inside_normal := -1.0
var touching := -1
var touching_bodies := -1
var clear := -1
var dropped := -1.0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	var space := get_world_3d().direct_space_state
	var far := space.intersect_ray(PhysicsRayQueryParameters3D.create(Vector3(5.0, 6.0, 0.0), Vector3(5.0, -6.0, 0.0)))
	far_hit = not far.is_empty()
	if far:
		far_y = far.position.y
		far_up = far["normal"].y
	var past := space.intersect_ray(PhysicsRayQueryParameters3D.create(Vector3(40.0, 6.0, 0.0), Vector3(40.0, -6.0, 0.0)))
	past_hit = not past.is_empty()
	# Down at the Lander (layer 4) on the floor (layer 1): a mask of layer 2 meets neither, one of 4 the Lander's top
	var blind := space.intersect_ray(PhysicsRayQueryParameters3D.create(Vector3(10.0, 6.0, 0.0), Vector3(10.0, -6.0, 0.0), 2))
	blind_hit = not blind.is_empty()
	var query := PhysicsRayQueryParameters3D.create(Vector3(10.0, 6.0, 0.0), Vector3(10.0, -6.0, 0.0))
	query.collision_mask = 4
	var lander := space.intersect_ray(query)
	if lander:
		lander_y = lander.position.y
	# From the Lander's middle down: with hit_from_inside, the Lander itself, where the ray starts, with no normal
	var inner := PhysicsRayQueryParameters3D.create(Vector3(10.0, 0.5, 0.0), Vector3(10.0, -6.0, 0.0))
	inner.hit_from_inside = true
	inner.hit_back_faces = true
	var within := space.intersect_ray(inner)
	if within:
		inside_y = within.position.y
		inside_normal = within.normal.length()
	# Shape queries over the Lander (its top at y 1): a ball of radius 0.5 at y 1.2 overlaps it, one of 0.1 doesn't, and
	# a box dropped from y 6 meets it at y 1.5 (its half height 0.5 above the top), 0.45 of the way down 10
	var ball := SphereShape3D.new()
	ball.radius = 0.5
	var shape_query := PhysicsShapeQueryParameters3D.new()
	shape_query.shape = ball
	shape_query.transform = Transform3D(Basis(), Vector3(10.0, 1.2, 0.0))
	shape_query.collision_mask = 4
	var near := space.intersect_shape(shape_query)
	touching = near.size()
	touching_bodies = 0
	for r in near:
		if r.collider is RigidBody3D:
			touching_bodies += 1
	ball.radius = 0.1
	var small := PhysicsShapeQueryParameters3D.new()
	small.shape = ball
	small.transform = Transform3D(Basis(), Vector3(10.0, 1.2, 0.0))
	var none := space.intersect_shape(small)
	clear = none.size()
	var drop := PhysicsShapeQueryParameters3D.new()
	drop.shape = BoxShape3D.new()
	drop.transform = Transform3D(Basis(), Vector3(10.0, 6.0, 0.0))
	drop.motion = Vector3(0.0, -10.0, 0.0)
	drop.collision_mask = 4
	var fall := space.cast_motion(drop)
	dropped = fall[0]
