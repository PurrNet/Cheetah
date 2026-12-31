class_name RigWalker
extends SimulatedCharacterBody3D

# Test-only: a character that turns past a quarter, moves for as long as it slides, and turns on

@export var slides := 0
var ticks := 0
var angles := Vector3.ZERO


#@simulate
func _step(_delta: float) -> void:
	rotation += Vector3(0.3, 0.4, 0.05)
	if ticks < slides:
		move_and_slide()
	ticks += 1
	angles = rotation
