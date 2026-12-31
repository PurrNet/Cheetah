class_name Seeker
extends SimulatedRigidBody3D

# Rays as Godot's physics casts them: a query made where it's cast, or in a local that passes this body, and what it
# hit read as a Dictionary's keys or its attributes

var ground := 0.0
var seen: Node3D
var blocked := false


#@simulate
func _step(_delta: float) -> void:
	var space := get_world_3d().direct_space_state
	var down := space.intersect_ray(PhysicsRayQueryParameters3D.create(position, position + Vector3.DOWN * 10.0))
	if down:
		ground = down.position.y
	var query := PhysicsRayQueryParameters3D.create(position, position + Vector3(0.0, 0.0, -5.0))
	query.exclude = [self]
	query.collide_with_areas = true
	var ahead := get_world_3d().direct_space_state.intersect_ray(query)
	blocked = not ahead.is_empty()
	if blocked and ahead["normal"].y < 0.5:
		seen = ahead.collider
	# Shapes: what a capsule here overlaps, past this body, and how far a box moved down goes
	var hull := CapsuleShape3D.new()
	hull.height = 3.0
	var around := PhysicsShapeQueryParameters3D.new()
	around.shape = hull
	around.transform = global_transform
	around.exclude = [self]
	var crowd := space.intersect_shape(around)
	if crowd:
		for other in crowd:
			seen = other.collider
	for other in crowd:
		seen = other["collider"]
	for other in space.intersect_shape(around):
		seen = other["collider"]
	var fall := PhysicsShapeQueryParameters3D.new()
	fall.shape = BoxShape3D.new()
	fall.transform = Transform3D(Basis(), position)
	fall.motion = Vector3.DOWN * 4.0
	fall.exclude = [self]
	var drop := space.cast_motion(fall)
	ground = drop[0] * 4.0
	# Queries of the same name in two branches: each is its branch's own
	if blocked:
		var here := PhysicsRayQueryParameters3D.create(position, position + Vector3.UP)
		here.collide_with_areas = true
		var up := space.intersect_ray(here)
		blocked = not up.is_empty()
	elif ground > 1.0:
		var here := PhysicsRayQueryParameters3D.create(position, position + Vector3.UP)
		here.hit_from_inside = true
		here.hit_back_faces = false
		var up := space.intersect_ray(here)
		blocked = not up.is_empty()
