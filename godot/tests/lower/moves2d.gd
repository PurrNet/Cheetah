class_name Dancer2D
extends SimulatedAnimatableBody2D

# Node2D's own methods that move and turn a node


#@simulate
func _step(delta: float) -> void:
	translate(Vector2(delta, 0))
	global_translate(Vector2(0, delta))
	rotate(delta)
	look_at(Vector2(100, 50))
