class_name Gate
extends SimulatedRigidBody3D
# What a query is asked with chooses its cast as the game is built, so it can't be one thing or another as a branch ran

var age := 0


#@simulate
func step(_delta: float) -> void:
	var space := get_world_3d().direct_space_state
	var ray := PhysicsRayQueryParameters3D.create(global_position, global_position + Vector3.DOWN)
	if age > 2:
		ray.exclude = [get_rid()]
	ray.hit_back_faces = age > 2
	var hit := space.intersect_ray(ray)
	if hit:
		age += 1
	var query := PhysicsShapeQueryParameters3D.new()
	var ball := SphereShape3D.new()
	query.shape = ball
	for i in 2:
		var near := space.intersect_shape(query)
		age += near.size()
		query.collision_mask = 3
