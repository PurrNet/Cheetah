class_name Lookout
extends SimulatedRigidBody3D

# Each branch makes its own query, all of them by one name: what one is asked isn't asked of the next

@export var how := "near"
var seen := 0


#@simulate
func _step(_delta: float) -> void:
	var space := get_world_3d().direct_space_state
	var end := position + Vector3.DOWN
	if how == "areas":
		var ray := PhysicsRayQueryParameters3D.create(position, end)
		ray.collide_with_areas = true
		var hit := space.intersect_ray(ray)
		if hit:
			seen += 1
	elif how == "inside":
		var ray := PhysicsRayQueryParameters3D.create(position, end, 2)
		ray.hit_from_inside = true
		var hit := space.intersect_ray(ray)
		if hit:
			seen += 2
	elif how == "shape":
		var ray := PhysicsShapeQueryParameters3D.new()
		ray.shape = SphereShape3D.new()
		ray.exclude = [self]
		var near := space.intersect_shape(ray)
		seen += near.size()
	else:
		var ray := PhysicsShapeQueryParameters3D.new()
		ray.shape = BoxShape3D.new()
		ray.transform = global_transform
		var near := space.intersect_shape(ray)
		seen += near.size()
