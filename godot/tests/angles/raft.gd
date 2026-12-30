class_name RigRaft
extends SimulatedAnimatableBody3D

# Test-only: a body that code turns, past a quarter

var ticks := 0
var angles := Vector3.ZERO


#@simulate
func _rock(_delta: float) -> void:
	rotation += Vector3(0.1, 0, 0)
	ticks += 1
	angles = rotation
