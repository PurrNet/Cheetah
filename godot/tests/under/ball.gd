class_name RigBall
extends SimulatedIdentity

# Test-only: pull.gd moves and turns it (rig.tscn)

var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 8:
		scale = Vector3(2, 1, 1)
