class_name RigCounter
extends SimulatedIdentity

# Test-only: counts the ticks it runs in, which stop while its node is disabled (rig.tscn)

var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
