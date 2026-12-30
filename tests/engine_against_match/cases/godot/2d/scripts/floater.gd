class_name Floater
extends SimulatedCharacterBody2D

# A character seen from above, that goes one way

@export var run := Vector2.ZERO
var floor := false
var wall := false


#@simulate
func _step(_delta: float) -> void:
	velocity = run
	move_and_slide()
	floor = is_on_floor()
	wall = is_on_wall()
