class_name Roller
extends SimulatedAnimatableBody2D

@export var next: Roller
@export var ground: StaticBody2D


#@simulate
func _step(_delta: float) -> void:
	constant_linear_velocity = Vector2(120, 0)
	constant_angular_velocity += 1
	next.constant_angular_velocity = constant_angular_velocity * 2.0
	ground.constant_linear_velocity.x = next.constant_linear_velocity.y
