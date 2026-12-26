class_name TestMovesProblems
extends SimulatedRigidBody3D

# What's refused of a RigidBody3D's tried moves


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	move_and_collide(linear_velocity * delta)
	move_and_collide(linear_velocity * delta, true, 0.5)
	if test_move(global_transform, Vector2.DOWN):
		linear_velocity = Vector3.ZERO
	if test_move(global_transform.translated(1.0), Vector3.DOWN):
		linear_velocity = Vector3.ZERO
