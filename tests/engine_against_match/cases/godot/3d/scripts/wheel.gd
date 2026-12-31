class_name Wheel
extends SimulatedIdentity

# Rolls about its own x, by an angle of its `rotation`

var angles := Vector3.ZERO


#@simulate
func _roll(delta: float) -> void:
	rotation.x += 3.0 * delta
	angles = rotation
