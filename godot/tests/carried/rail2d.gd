class_name RigRail2D
extends SimulatedIdentity2D

# Test-only: goes along every tick, with the lift under it that has a script of its own (rig2d.tscn)

var ticks := 0


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	position += Vector2(100, 0) * delta
