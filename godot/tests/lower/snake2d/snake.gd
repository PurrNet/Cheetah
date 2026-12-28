class_name Snake
extends SimulatedIdentity2D

# A 2D node that isn't a body, moved by itself and by another node

var cell := Vector2i.ZERO


#@simulate
func _step(_delta: float) -> void:
	position.y = 10.0
	position.x += 2.0
	position = Vector2(cell) * 16.0
