class_name Seer
extends SimulatedIdentity2D

# Casts a ray each tick, from where it is toward `to` as it's turned: at layer 1, at layer 2, at all, at areas
# too, or from inside of what it starts in

@export var how := "layer_1"
@export var to := Vector2(0, 500)
@export var way := Vector2.ZERO
var hit := false
var at := Vector2.ZERO
var normal := Vector2.ZERO


#@simulate
func _look(delta: float) -> void:
	position += way * delta
	var from := global_position
	var end := from + to.rotated(global_rotation)
	hit = false
	at = Vector2.ZERO
	normal = Vector2.ZERO
	var space := get_world_2d().direct_space_state
	if how == "layer_1":
		var found := space.intersect_ray(PhysicsRayQueryParameters2D.create(from, end, 1))
		if found:
			hit = true
			at = found.position
			normal = found.normal
	elif how == "layer_2":
		var found := space.intersect_ray(PhysicsRayQueryParameters2D.create(from, end, 2))
		if found:
			hit = true
			at = found.position
			normal = found.normal
	elif how == "all":
		var found := space.intersect_ray(PhysicsRayQueryParameters2D.create(from, end))
		if found:
			hit = true
			at = found.position
			normal = found.normal
	elif how == "areas_too":
		var ray := PhysicsRayQueryParameters2D.create(from, end)
		ray.collide_with_areas = true
		var found := space.intersect_ray(ray)
		if found:
			hit = true
			at = found.position
			normal = found.normal
	elif how == "inside":
		var ray := PhysicsRayQueryParameters2D.create(from, end)
		ray.hit_from_inside = true
		var found := space.intersect_ray(ray)
		if found:
			hit = true
			at = found.position
			normal = found.normal
