class_name RigBall2D
extends SimulatedIdentity2D

# Test-only: pull2d.gd moves and turns it (rig2d.tscn)

var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 8:
		scale = Vector2(2, 1)
