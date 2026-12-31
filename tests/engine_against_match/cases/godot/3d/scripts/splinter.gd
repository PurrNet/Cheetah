class_name Splinter
extends SimulatedIdentity


#@simulate
func _step(delta: float) -> void:
	position += Vector3(1, 0, 0) * delta
