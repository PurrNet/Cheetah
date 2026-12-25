class_name Roller
extends SimulatedRigidBody2D

func _ready() -> void:
	Simulated.on(body_entered, _touch)

func _touch(body: Node2D) -> void:
	if body is Cargo:
		return
