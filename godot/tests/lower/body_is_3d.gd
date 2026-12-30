class_name Roller
extends SimulatedRigidBody3D

func _ready() -> void:
	Simulated.on(body_entered, _touch)

func _touch(body: Node3D) -> void:
	if body is Cargo:
		return
	var cargo := body as Cargo
