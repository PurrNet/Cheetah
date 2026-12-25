class_name Cube3D
extends SimulatedRigidBody3D


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	position.y += 0.1
