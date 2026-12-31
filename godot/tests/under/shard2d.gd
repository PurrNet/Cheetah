class_name RigShard2D
extends SimulatedIdentity2D

# Test-only: make2d.gd makes it beside itself, on the plain node that is under (rig2d.tscn)

var ticks := 0
var at := Vector2.ZERO


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks <= 10:
		position += Vector2(0, 1)
	at = position
