class_name RigCrate2D
extends SimulatedRigidBody2D

# Test-only: a crate of 3 kg that code makes, drifting as its scene says until the code says otherwise (crate2d.tscn)

@export var kind := 0
var began := Vector2.ZERO


#@on(early_spawned)
func _begin() -> void:
	began = linear_velocity


func launch(by: Vector2) -> Vector2:
	linear_velocity += by
	return linear_velocity
