class_name SeerFronts
extends SimulatedIdentity

# Casts a ray each tick that passes the back of every triangle

@export var to := Vector3(0, -5, 0)
var hit := false
var at := Vector3.ZERO
var normal := Vector3.ZERO


#@simulate
func _look(_delta: float) -> void:
	var ray := PhysicsRayQueryParameters3D.create(global_position, to_global(to))
	ray.hit_back_faces = false
	var found := get_world_3d().direct_space_state.intersect_ray(ray)
	hit = false
	at = Vector3.ZERO
	normal = Vector3.ZERO
	if found:
		hit = true
		at = found.position
		normal = found.normal
