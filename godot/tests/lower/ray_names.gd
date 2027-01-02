# What the match keeps of a ray, a shape and a cast is named for the script's own, and a script may have those names too
class_name Gun
extends SimulatedRigidBody3D

var hits := 0
var far := 0.0


#@simulate
func _step(_delta: float) -> void:
	var space := get_world_3d().direct_space_state
	var ray_from := global_position
	var ray_to := ray_from + Vector3.UP
	var ray := PhysicsRayQueryParameters3D.create(ray_from, ray_to)
	var hit := space.intersect_ray(ray)
	var hit_found := not hit.is_empty()
	if hit_found:
		hits += 1
		far = ray_from.distance_to(hit.position)
	var ball_radius := 2.0
	var ball := SphereShape3D.new()
	ball.radius = ball_radius
	var query := PhysicsShapeQueryParameters3D.new()
	query.shape = ball
	query.transform = global_transform
	query.motion = Vector3.UP
	var moved := space.cast_motion(query)
	var moved_fraction := moved[0]
	far += moved_fraction


#@simulate
func _look(_delta: float) -> void:
	var past := Simulated.rewind_3d()
	var past_ok := past != null
	if past_ok:
		hits += 1
