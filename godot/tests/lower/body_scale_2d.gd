class_name Crate
extends SimulatedRigidBody2D

func _ready() -> void:
	Simulated.on(tick, _step)

func _step(_delta: float) -> void:
	scale *= 2.0
