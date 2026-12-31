class_name Shifter
extends SimulatedIdentity2D

# Moves itself by the world's axes


#@simulate
func _step(delta: float) -> void:
	global_translate(Vector2(50, 25) * delta)
