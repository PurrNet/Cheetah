class_name CrateBody
extends SimulatedRigidBody3D

@export var anchor: RigNode


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	if anchor != null:
		reparent(anchor)
