class_name Rocket
extends SimulatedIdentity2D

# Goes the way it looks, as Godot's tutorials write it


#@simulate
func _step(delta: float) -> void:
	position += transform.x * 100.0 * delta
