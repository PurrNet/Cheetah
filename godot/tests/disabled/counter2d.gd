class_name RigCounter2D
extends SimulatedIdentity2D

# Test-only: counts the ticks it runs in, which stop while its node is disabled (rig2d.tscn)

var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
