class_name RigCrate
extends SimulatedRigidBody3D

# Test-only: a crate of 3 kg that code makes, drifting as its scene says until the code says otherwise (crate.tscn)

@export var kind := 0
var began := Vector3.ZERO


#@on(early_spawned)
func _begin() -> void:
	began = linear_velocity


func launch(by: Vector3) -> Vector3:
	linear_velocity += by
	return linear_velocity
