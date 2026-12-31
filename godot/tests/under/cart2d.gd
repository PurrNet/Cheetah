class_name RigCart2D
extends SimulatedIdentity2D

# Test-only: moves, and hop2d.gd goes under it (rig2d.tscn)

var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks <= 30:
		position += Vector2(0, 1)
