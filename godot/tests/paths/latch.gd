class_name RigLatch
extends SimulatedComponent

# Test-only: a component on the door, that lever.gd finds by its node's path

var keys := 2
var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
