class_name Splinter
extends SimulatedIdentity2D


#@simulate
func _step(delta: float) -> void:
	position += Vector2(60, 0) * delta
