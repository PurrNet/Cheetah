class_name Wheel
extends SimulatedIdentity

# Goes on past 90 degrees, by an angle of its own: kept


#@simulate
func _roll(delta: float) -> void:
	rotation.x += 3.0 * delta
