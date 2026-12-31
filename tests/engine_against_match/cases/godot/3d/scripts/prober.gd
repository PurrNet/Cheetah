class_name Prober
extends SimulatedIdentity

# Asks how many bodies a shape overlaps where it is, and how far it goes along `motion`

@export var shape := "ball"
@export var size := 1.0
@export var motion := Vector3(0, -1, 0)
@export var way := Vector3.ZERO
var found := 0
var free := 0.0


#@simulate
func _look(delta: float) -> void:
	position += way * delta
	var space := get_world_3d().direct_space_state
	if shape == "ball":
		var ball := SphereShape3D.new()
		ball.radius = size
		var asked := PhysicsShapeQueryParameters3D.new()
		asked.shape = ball
		asked.transform = global_transform
		var met := space.intersect_shape(asked)
		found = met.size()
		var cast := PhysicsShapeQueryParameters3D.new()
		cast.shape = ball
		cast.transform = global_transform
		cast.motion = motion
		var way_free := space.cast_motion(cast)
		free = way_free[0]
	elif shape == "box":
		var box := BoxShape3D.new()
		box.size = Vector3(size, size, size)
		var asked := PhysicsShapeQueryParameters3D.new()
		asked.shape = box
		asked.transform = global_transform
		var met := space.intersect_shape(asked)
		found = met.size()
		var cast := PhysicsShapeQueryParameters3D.new()
		cast.shape = box
		cast.transform = global_transform
		cast.motion = motion
		var way_free := space.cast_motion(cast)
		free = way_free[0]
	elif shape == "layer_2":
		var ball := SphereShape3D.new()
		ball.radius = size
		var asked := PhysicsShapeQueryParameters3D.new()
		asked.shape = ball
		asked.transform = global_transform
		asked.collision_mask = 2
		var met := space.intersect_shape(asked)
		found = met.size()
		var cast := PhysicsShapeQueryParameters3D.new()
		cast.shape = ball
		cast.transform = global_transform
		cast.motion = motion
		cast.collision_mask = 2
		var way_free := space.cast_motion(cast)
		free = way_free[0]
	elif shape == "areas":
		var ball := SphereShape3D.new()
		ball.radius = size
		var asked := PhysicsShapeQueryParameters3D.new()
		asked.shape = ball
		asked.transform = global_transform
		asked.collide_with_areas = true
		var met := space.intersect_shape(asked)
		found = met.size()
	else:
		var capsule := CapsuleShape3D.new()
		capsule.radius = size * 0.5
		capsule.height = size * 2.0
		var asked := PhysicsShapeQueryParameters3D.new()
		asked.shape = capsule
		asked.transform = global_transform
		var met := space.intersect_shape(asked)
		found = met.size()
		var cast := PhysicsShapeQueryParameters3D.new()
		cast.shape = capsule
		cast.transform = global_transform
		cast.motion = motion
		var way_free := space.cast_motion(cast)
		free = way_free[0]
