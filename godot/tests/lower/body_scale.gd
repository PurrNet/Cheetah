class_name Plate
extends SimulatedAnimatableBody3D

func _ready() -> void:
	Simulated.on(tick, _step)

func _step(_delta: float) -> void:
	scale = Vector3(2, 2, 2)
