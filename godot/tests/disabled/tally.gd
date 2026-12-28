class_name RigTally
extends SimulatedComponent

# Test-only: counts beside a counter, and stops with it, as its node is under the counter's (rig.tscn)

var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
