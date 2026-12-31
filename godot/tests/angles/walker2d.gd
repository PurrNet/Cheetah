class_name RigWalker2D
extends SimulatedCharacterBody2D

# Test-only: a character that turns past a quarter, moves for as long as it slides, and turns on

@export var slides := 0
var ticks := 0
var angles := 0.0


#@simulate
func _step(_delta: float) -> void:
	rotation += 0.4
	if ticks < slides:
		move_and_slide()
	ticks += 1
	angles = rotation
