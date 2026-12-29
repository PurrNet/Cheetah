class_name RigRail
extends SimulatedIdentity

# Test-only: goes along every tick, with the lift under it that has a script of its own (rig.tscn)

var ticks := 0


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	position += Vector3(2, 0, 0) * delta
