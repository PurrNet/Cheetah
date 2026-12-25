class_name Health
extends SimulatedRigidBody3D

@export var next: Health
var hp := 100.0


func hurt(by: float) -> void:
	hp -= by


func lives() -> bool:
	return hp > 0.0
