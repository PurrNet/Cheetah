class_name RigSlab
extends SimulatedIdentity

# Test-only: a class that isn't a body's, on a body (slab.tscn), which make.gd makes beside itself

var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
