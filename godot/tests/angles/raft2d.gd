class_name RigRaft2D
extends SimulatedAnimatableBody2D

# Test-only: a body that code turns, past a quarter

var ticks := 0
var angles := 0.0


#@simulate
func _rock(_delta: float) -> void:
	rotation += 0.1
	ticks += 1
	angles = rotation
