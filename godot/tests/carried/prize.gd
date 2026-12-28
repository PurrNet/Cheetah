class_name RigPrize
extends SimulatedRigidBody3D

# Test-only: a body with no weight, for a reach to meet (rig.tscn)

var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
