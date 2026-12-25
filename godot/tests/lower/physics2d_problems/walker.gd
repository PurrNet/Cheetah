class_name Walker
extends SimulatedCharacterBody2D

# What a simulated 2D character can't do: a RigidBody2D's impulse and speed, a turn in degrees, a 3D ray, a 3D shape
# in a 2D query, and move_and_slide with an argument


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	apply_central_impulse(Vector2.UP)
	linear_velocity = Vector2.ZERO
	rotation_degrees = 90.0
	var space := get_world_2d().direct_space_state
	var hit := space.intersect_ray(PhysicsRayQueryParameters3D.create(Vector3.ZERO, Vector3.DOWN))
	var q := PhysicsShapeQueryParameters2D.new()
	q.shape = SphereShape3D.new()
	move_and_slide(velocity)
