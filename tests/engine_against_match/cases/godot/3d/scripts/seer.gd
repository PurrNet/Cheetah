class_name Seer
extends SimulatedIdentity

# Casts a ray each tick, from where it is toward `to` as it's turned: at layer 1, at layer 2, at all, at areas
# too, or from inside of what it starts in

@export var how := "layer_1"
@export var to := Vector3(0, -5, 0)
@export var way := Vector3.ZERO
var hit := false
var at := Vector3.ZERO
var normal := Vector3.ZERO


#@simulate
func _look(delta: float) -> void:
	position += way * delta
	var from := global_position
	var end := to_global(to)
	hit = false
	at = Vector3.ZERO
	normal = Vector3.ZERO
	var space := get_world_3d().direct_space_state
	if how == "layer_1":
		var found := space.intersect_ray(PhysicsRayQueryParameters3D.create(from, end, 1))
		if found:
			hit = true
			at = found.position
			normal = found.normal
	elif how == "layer_2":
		var found := space.intersect_ray(PhysicsRayQueryParameters3D.create(from, end, 2))
		if found:
			hit = true
			at = found.position
			normal = found.normal
	elif how == "all":
		var found := space.intersect_ray(PhysicsRayQueryParameters3D.create(from, end))
		if found:
			hit = true
			at = found.position
			normal = found.normal
	elif how == "areas_too":
		var ray := PhysicsRayQueryParameters3D.create(from, end)
		ray.collide_with_areas = true
		var found := space.intersect_ray(ray)
		if found:
			hit = true
			at = found.position
			normal = found.normal
	elif how == "inside":
		var ray := PhysicsRayQueryParameters3D.create(from, end)
		ray.hit_from_inside = true
		var found := space.intersect_ray(ray)
		if found:
			hit = true
			at = found.position
			normal = found.normal
