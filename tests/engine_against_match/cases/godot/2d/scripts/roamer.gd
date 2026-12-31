class_name Roamer
extends SimulatedIdentity2D

# Moves itself in one of the ways a Node2D has, under whatever parent the scene gives it

@export var how := ""
@export var amount := Vector2.ZERO
@export var spin := 0.0
@export var goal: Node2D
var there := Vector2.ZERO


#@simulate
func _step(delta: float) -> void:
	if how == "position":
		position += amount * delta
	elif how == "global_position":
		global_position += amount * delta
	elif how == "translate":
		translate(amount * delta)
	elif how == "rotate":
		rotate(spin * delta)
	elif how == "rotation":
		rotation += spin * delta
	elif how == "global_rotation":
		global_rotation += spin * delta
	elif how == "look_at":
		look_at(goal.global_position)
	elif how == "forward":
		position += Vector2.from_angle(rotation) * amount.x * delta
	elif how == "global_forward":
		global_position += Vector2.from_angle(global_rotation) * amount.x * delta
	there = global_position
