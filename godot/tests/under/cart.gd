class_name RigCart
extends SimulatedIdentity

# Test-only: moves, and hop.gd goes under it (rig.tscn)

var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks <= 30:
		position += Vector3(0, 0.1, 0)
