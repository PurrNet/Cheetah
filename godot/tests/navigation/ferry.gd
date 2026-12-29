class_name RigFerry
extends SimulatedAnimatableBody3D

# Test-only: takes the region under it along (rig.tscn)

var ticks := 0


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	if ticks <= 30:
		position.x += 6.0 * delta
