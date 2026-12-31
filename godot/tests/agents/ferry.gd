class_name RigFerry
extends SimulatedAnimatableBody3D

# Test-only: goes 1 m along the world's z

var ticks := 0


#@simulate
func _sail(delta: float) -> void:
	ticks += 1
	if ticks <= 60:
		global_position.z += delta
