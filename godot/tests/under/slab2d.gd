class_name RigSlab2D
extends SimulatedIdentity2D

# Test-only: a class that isn't a body's, on a body (slab2d.tscn), which make2d.gd makes beside itself

var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
