class_name RigPrize2D
extends SimulatedRigidBody2D

# Test-only: a body with no weight, for a reach to meet (rig2d.tscn)

var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
